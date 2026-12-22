// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTerrainTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Landscape.h"
#include "LandscapeLayerInfoObject.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderTerrainTest, Log, All);

namespace WorldBuilderTerrainTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RTSWorldBuilderTerrainTest");
	const TCHAR* const ShotsArgument = TEXT("RTSWorldBuilderShots=");
	const TCHAR* const ComponentsArgument = TEXT("RTSWorldBuilderComponents=");
	constexpr double SettleSeconds = 4.0;
	constexpr double NavmeshTimeoutSeconds = 600.0;
	constexpr int32 FramesBeforePicture = 90;
	constexpr int32 FramesAfterPicture = 20;
	constexpr int32 FramesBeforeExit = 5;
	constexpr float CollisionToleranceCm = 1.5f;
	constexpr int32 CollisionSampleStep = 13;
	constexpr double TraceHalfHeightCm = 30000.0;
	constexpr float NavHeightToleranceCm = 120.f;
	constexpr float FieldOfView = 60.f;

	// Test ground, in vertices from the centre of the terrain.
	const FVector2D HillOffset(0.0, 0.0);
	constexpr float HillRadius = 45.f;
	constexpr float HillHeightCm = 1200.f;
	const FVector2D CliffOffset(90.0, 0.0);
	constexpr float CliffRadius = 18.f;
	constexpr float CliffHeightCm = 1500.f;
	const FVector2D PitOffset(-80.0, 0.0);
	constexpr float PitRadius = 30.f;
	constexpr float PitDepthCm = 600.f;
	const FVector2D NoiseOffset(0.0, 90.0);
	constexpr float NoiseRadius = 35.f;
	const FVector2D FlatOffset(0.0, -70.0);
	const FVector2D FirstPaintOffset(-110.0, -110.0);
	constexpr float PaintSpacing = 22.f;
	constexpr float PaintRadius = 9.f;
	constexpr float FullStrengthRaiseCmPerSecond = 1500.f;

	FWorldBuilderBrushStamp MakeStamp(const FVector2D& Center, const float Radius, const float Falloff, const float HeightCm)
	{
		FWorldBuilderBrushStamp Stamp;
		Stamp.Center = Center;
		Stamp.Radius = Radius;
		Stamp.Falloff = Falloff;
		Stamp.Strength = 1.f;
		Stamp.DeltaSeconds = HeightCm / FullStrengthRaiseCmPerSecond;
		return Stamp;
	}

	FVector2D GetTerrainCentre(const UWorldBuilderTerrain& Terrain)
	{
		return FVector2D(Terrain.GetData().GetQuadCount()) * 0.5;
	}
}

bool UWorldBuilderTerrainTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), WorldBuilderTerrainTestPrivate::TestSwitch);
}

TStatId UWorldBuilderTerrainTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderTerrainTestSubsystem, STATGROUP_Tickables);
}

bool UWorldBuilderTerrainTestSubsystem::GetIsValidTerrain() const
{
	if (IsValid(M_Terrain))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Terrain", "GetIsValidTerrain", this);
	return false;
}

void UWorldBuilderTerrainTestSubsystem::EnterPhase(const EWorldBuilderTerrainTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = FPlatformTime::Seconds();
	M_NextView = 0;
	M_FramesInView = 0;
}

void UWorldBuilderTerrainTestSubsystem::Tick(const float DeltaTime)
{
	using namespace WorldBuilderTerrainTestPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_PhaseStartSeconds <= 0.0)
	{
		M_PhaseStartSeconds = FPlatformTime::Seconds();
	}
	const double PhaseSeconds = FPlatformTime::Seconds() - M_PhaseStartSeconds;
	switch (M_Phase)
	{
	case EWorldBuilderTerrainTestPhase::WaitingForFirstNavmesh:
		if (PhaseSeconds > SettleSeconds && GetIsNavmeshReady())
		{
			UE_LOG(LogRTSWorldBuilderTerrainTest, Display, TEXT("RTS_WORLDBUILDER_TERRAIN_TEST first navmesh after %.1f s"), PhaseSeconds);
			StartTest() ? EnterPhase(EWorldBuilderTerrainTestPhase::ShootingBefore) : Finish();
		}
		return;
	case EWorldBuilderTerrainTestPhase::ShootingBefore:
		if (TickPictures(TEXT("before")))
		{
			EditTerrain();
			EnterPhase(EWorldBuilderTerrainTestPhase::WaitingForNavmesh);
		}
		return;
	case EWorldBuilderTerrainTestPhase::WaitingForNavmesh:
		if (PhaseSeconds > 1.0 && (GetIsNavmeshReady() || PhaseSeconds > NavmeshTimeoutSeconds))
		{
			UE_LOG(LogRTSWorldBuilderTerrainTest, Display, TEXT("RTS_WORLDBUILDER_TERRAIN_TEST navmesh of the edit after %.1f s"), PhaseSeconds);
			CheckCollision();
			CheckPhysicalMaterials();
			CheckNavmesh();
			EnterPhase(EWorldBuilderTerrainTestPhase::ShootingAfter);
		}
		return;
	case EWorldBuilderTerrainTestPhase::ShootingAfter:
		if (TickPictures(TEXT("after")))
		{
			Finish();
		}
		return;
	case EWorldBuilderTerrainTestPhase::Exiting:
		if (--M_ExitFramesLeft <= 0)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
}

bool UWorldBuilderTerrainTestSubsystem::GetIsNavmeshReady() const
{
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	return IsValid(NavigationSystem) && not NavigationSystem->IsNavigationBuildInProgress();
}

bool UWorldBuilderTerrainTestSubsystem::StartTest()
{
	using namespace WorldBuilderTerrainTestPrivate;
	int32 ComponentsPerSide = 0;
	FParse::Value(FCommandLine::Get(), ComponentsArgument, ComponentsPerSide);
	M_Terrain = NewObject<UWorldBuilderTerrain>(this);
	FString Error;
	const double Start = FPlatformTime::Seconds();
	const bool bIsBound = M_Terrain->Bind(UWorldBuilderTerrain::FindLandscape(*GetWorld()), ComponentsPerSide, Error);
	Check(bIsBound, TEXT("bind"), FString::Printf(TEXT("%.0f ms %s"), (FPlatformTime::Seconds() - Start) * 1000.0, *Error));
	if (not bIsBound)
	{
		return false;
	}
	const FWorldBuilderTerrainData& Data = M_Terrain->GetData();
	UE_LOG(LogRTSWorldBuilderTerrainTest, Display, TEXT("RTS_WORLDBUILDER_TERRAIN_TEST terrain %s quads, %d layers"),
	       *Data.GetQuadCount().ToString(), Data.GetLayerCount());

	const FVector Centre = M_Terrain->VertexToWorld(GetTerrainCentre(*M_Terrain));
	const FVector Paint = M_Terrain->VertexToWorld(GetTerrainCentre(*M_Terrain) + FirstPaintOffset + FVector2D(55.0, 20.0));
	M_Views = {
		{TEXT("game"), Centre + FVector(-6000.0, -3000.0, 4500.0), Centre},
		{TEXT("far"), Centre + FVector(-16000.0, -9000.0, 16000.0), Centre},
		{TEXT("low"), Centre + FVector(-5500.0, 6500.0, 900.0), Centre + FVector(0.0, 0.0, 500.0)},
		{TEXT("paint"), Paint + FVector(-4500.0, 0.0, 9000.0), Paint}
	};
	return true;
}

void UWorldBuilderTerrainTestSubsystem::EditTerrain()
{
	using namespace WorldBuilderTerrainTestPrivate;
	if (not GetIsValidTerrain())
	{
		return;
	}
	FWorldBuilderTerrainData& Data = M_Terrain->GetMutableData();
	const FVector2D Centre = GetTerrainCentre(*M_Terrain);
	const double Start = FPlatformTime::Seconds();
	WorldBuilderBrush::Sculpt(Data, EWorldBuilderSculptMode::Raise, MakeStamp(Centre + HillOffset, HillRadius, 0.7f, HillHeightCm));
	WorldBuilderBrush::Sculpt(Data, EWorldBuilderSculptMode::Raise, MakeStamp(Centre + CliffOffset, CliffRadius, 0.1f, CliffHeightCm));
	WorldBuilderBrush::Sculpt(Data, EWorldBuilderSculptMode::Lower, MakeStamp(Centre + PitOffset, PitRadius, 0.8f, PitDepthCm));
	WorldBuilderBrush::Sculpt(Data, EWorldBuilderSculptMode::Noise, MakeStamp(Centre + NoiseOffset, NoiseRadius, 0.4f, 900.f));
	PaintLayerSpots();
	const double Edited = FPlatformTime::Seconds();
	const FIntRect Everything = Data.GetVertexRect();
	M_Terrain->ApplyHeights(Everything);
	const double Heights = FPlatformTime::Seconds();
	M_Terrain->ApplyWeights(Everything);
	const double Weights = FPlatformTime::Seconds();
	M_Terrain->ApplyCollision(Everything);
	const double Collision = FPlatformTime::Seconds();
	UE_LOG(LogRTSWorldBuilderTerrainTest, Display,
	       TEXT("RTS_WORLDBUILDER_TERRAIN_TEST times ms: brushes %.1f, all heights %.1f, all weights %.1f, all collision %.1f"),
	       (Edited - Start) * 1000.0, (Heights - Edited) * 1000.0, (Weights - Heights) * 1000.0, (Collision - Weights) * 1000.0);
}

void UWorldBuilderTerrainTestSubsystem::PaintLayerSpots()
{
	using namespace WorldBuilderTerrainTestPrivate;
	FWorldBuilderTerrainData& Data = M_Terrain->GetMutableData();
	constexpr int32 SpotsPerRow = 6;
	for (int32 Layer = 0; Layer < Data.GetLayerCount(); ++Layer)
	{
		const FVector2D Spot = GetTerrainCentre(*M_Terrain) + FirstPaintOffset
			+ FVector2D(Layer % SpotsPerRow, Layer / SpotsPerRow) * PaintSpacing;
		WorldBuilderBrush::Paint(Data, Layer, MakeStamp(Spot, PaintRadius, 0.3f, FullStrengthRaiseCmPerSecond));
	}
}

void UWorldBuilderTerrainTestSubsystem::CheckCollision()
{
	using namespace WorldBuilderTerrainTestPrivate;
	const FIntPoint Vertices = M_Terrain->GetData().GetVertexCount();
	int32 SampleCount = 0;
	int32 MissCount = 0;
	double LargestError = 0.0;
	for (int32 Y = 1; Y < Vertices.Y - 1; Y += CollisionSampleStep)
	{
		for (int32 X = 1; X < Vertices.X - 1; X += CollisionSampleStep)
		{
			const FVector Ground = M_Terrain->VertexToWorld(FVector2D(X, Y));
			const FVector Reach(0.0, 0.0, TraceHalfHeightCm);
			FHitResult Hit;
			++SampleCount;
			if (not GetWorld()->LineTraceSingleByChannel(Hit, Ground + Reach, Ground - Reach, COLLISION_TRACE_LANDSCAPE))
			{
				++MissCount;
				continue;
			}
			LargestError = FMath::Max(LargestError, FMath::Abs(Hit.ImpactPoint.Z - Ground.Z));
		}
	}
	Check(MissCount == 0 && LargestError <= CollisionToleranceCm, TEXT("collision_follows_sculpt"),
	      FString::Printf(TEXT("%d traces, %d missed, largest error %.2f cm"), SampleCount, MissCount, LargestError));
}

void UWorldBuilderTerrainTestSubsystem::CheckPhysicalMaterials()
{
	using namespace WorldBuilderTerrainTestPrivate;
	int32 WrongCount = 0;
	FString Found;
	const TArray<TObjectPtr<ULandscapeLayerInfoObject>>& Layers = M_Terrain->GetLayerInfos();
	for (int32 Layer = 0; Layer < Layers.Num(); ++Layer)
	{
		const FVector2D Spot = GetTerrainCentre(*M_Terrain) + FirstPaintOffset + FVector2D(Layer % 6, Layer / 6) * PaintSpacing;
		const FVector Ground = M_Terrain->VertexToWorld(Spot + FVector2D(0.3, 0.3));
		const FVector Reach(0.0, 0.0, TraceHalfHeightCm);
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.bReturnPhysicalMaterial = true;
		GetWorld()->LineTraceSingleByChannel(Hit, Ground + Reach, Ground - Reach, COLLISION_TRACE_LANDSCAPE, Params);
		const UPhysicalMaterial* Expected = Layers[Layer]->PhysMaterial;
		const UPhysicalMaterial* Actual = Hit.PhysMaterial.Get();
		Found += FString::Printf(TEXT("%s=%s "), *Layers[Layer]->LayerName.ToString(), *GetNameSafe(Actual));
		WrongCount += IsValid(Expected) && Expected != Actual ? 1 : 0;
	}
	Check(WrongCount == 0, TEXT("physical_materials_follow_paint"), Found);
}

void UWorldBuilderTerrainTestSubsystem::CheckNavmesh()
{
	int32 AgentCount = 0;
	for (TActorIterator<ANavigationData> It(GetWorld()); It; ++It)
	{
		if (It->GetName().Contains(TEXT("Abstract")))
		{
			continue;
		}
		++AgentCount;
		CheckNavmeshOfAgent(**It);
	}
	Check(AgentCount > 0, TEXT("navmesh_exists"), FString::Printf(TEXT("%d agents"), AgentCount));
}

void UWorldBuilderTerrainTestSubsystem::CheckNavmeshOfAgent(const ANavigationData& NavigationData)
{
	using namespace WorldBuilderTerrainTestPrivate;
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FVector2D Centre = GetTerrainCentre(*M_Terrain);
	auto GetIsReachable = [&](const FVector2D& Offset) -> bool
	{
		const FVector Extent(200.0, 200.0, NavHeightToleranceCm);
		FNavLocation Start;
		FNavLocation End;
		if (not NavigationSystem->ProjectPointToNavigation(M_Terrain->VertexToWorld(Centre + FlatOffset), Start, Extent, &NavigationData)
			|| not NavigationSystem->ProjectPointToNavigation(M_Terrain->VertexToWorld(Centre + Offset), End, Extent, &NavigationData))
		{
			return false;
		}
		const FPathFindingResult Path = NavigationData.FindPath(
			NavigationData.GetConfig(), FPathFindingQuery(this, NavigationData, Start.Location, End.Location));
		return Path.IsSuccessful() && Path.Path.IsValid() && not Path.IsPartial();
	};
	const bool bHill = GetIsReachable(HillOffset);
	const bool bPit = GetIsReachable(PitOffset);
	const bool bCliff = GetIsReachable(CliffOffset);
	Check(bHill && bPit && not bCliff, TEXT("navmesh_follows_sculpt"),
	      FString::Printf(TEXT("%s hill=%d pit=%d cliff=%d (want 1 1 0)"), *NavigationData.GetName(), bHill, bPit, bCliff));
}

bool UWorldBuilderTerrainTestSubsystem::TickPictures(const FString& Prefix)
{
	using namespace WorldBuilderTerrainTestPrivate;
	FString Folder;
	if (not FParse::Value(FCommandLine::Get(), ShotsArgument, Folder) || not M_Views.IsValidIndex(M_NextView))
	{
		return true;
	}
	if (M_FramesInView == 0)
	{
		SetView(M_Views[M_NextView]);
	}
	++M_FramesInView;
	if (M_FramesInView == FramesBeforePicture)
	{
		const FString File = FPaths::Combine(Folder, FString::Printf(TEXT("%s_%s.png"), *Prefix, *M_Views[M_NextView].Name));
		constexpr bool bShowUI = false;
		WorldBuilderTestChecks::RequestPicture(File, bShowUI);
	}
	if (M_FramesInView >= FramesBeforePicture + FramesAfterPicture)
	{
		M_FramesInView = 0;
		++M_NextView;
	}
	return M_NextView >= M_Views.Num();
}

void UWorldBuilderTerrainTestSubsystem::SetView(const FWorldBuilderTestView& View)
{
	if (not M_Camera.IsValid())
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>();
		M_Camera->GetCameraComponent()->SetFieldOfView(WorldBuilderTerrainTestPrivate::FieldOfView);
		M_Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	}
	M_Camera->SetActorLocationAndRotation(View.Eye, (View.Target - View.Eye).Rotation());
	if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
	{
		Controller->SetViewTarget(M_Camera.Get());
	}
}

void UWorldBuilderTerrainTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Details)
{
	M_FailedChecks += bCondition ? 0 : 1;
	UE_LOG(LogRTSWorldBuilderTerrainTest, Display, TEXT("RTS_WORLDBUILDER_TERRAIN_TEST check %s %s | %s"),
	       bCondition ? TEXT("ok") : TEXT("FAILED"), *Name, *Details);
}

void UWorldBuilderTerrainTestSubsystem::Finish()
{
	UE_LOG(LogRTSWorldBuilderTerrainTest, Display, TEXT("RTS_WORLDBUILDER_TERRAIN_TEST RESULT %s failed_checks=%d"),
	       M_FailedChecks == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedChecks);
	EnterPhase(EWorldBuilderTerrainTestPhase::Exiting);
	M_ExitFramesLeft = WorldBuilderTerrainTestPrivate::FramesBeforeExit;
}

#else

// The class must exist in every build because of its reflection data; without the map tests it is never created.
bool UWorldBuilderTerrainTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UWorldBuilderTerrainTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UWorldBuilderTerrainTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderTerrainTestSubsystem, STATGROUP_Tickables);
}

#endif
