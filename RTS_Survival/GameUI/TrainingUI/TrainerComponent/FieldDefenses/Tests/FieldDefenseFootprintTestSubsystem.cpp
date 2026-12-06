// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldDefenseFootprintTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpConstructionRulesHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PreviewToGridHelpers/MeshFootprintMask.h"
#include "RTS_Survival/Player/ConstructionPreview/PreviewToGridHelpers/PlacementTileReservation.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFieldDefenseFootprintTest, Log, All);

namespace FieldDefenseFootprintTestPrivate
{
	// Lets the map, the controller and the async spawner finish their own begin play first.
	constexpr float StartDelaySeconds = 3.f;
	// Tiles this far from the planned spot are searched for reserved squares; the largest defense spans about 8.
	constexpr int32 TileSearchRadius = 9;
	// Matches the grid overlay's per tile query: a full step minus its shrink, around the tiles' height.
	constexpr float TileQueryShrink = 0.5f;
	constexpr float TileQueryHalfHeight = 100.f;
	constexpr float TileQueryHeightAboveSpot = 10.f;
	// A screenshot or log flush is not needed; the exit only waits for the log line to be written.
	constexpr int32 FramesBeforeExit = 3;
	// While waiting to start, says which part of the game is not ready yet.
	constexpr float WaitLogIntervalSeconds = 5.f;

	const TArray<EBuildingExpansionType> FieldDefenseTypes = {
		EBuildingExpansionType::BTX_GerPak40Pit,
		EBuildingExpansionType::BTX_GerFlak37Pit,
		EBuildingExpansionType::BTX_GerMortarPit,
		EBuildingExpansionType::BTX_GerPuppchenPit,
		EBuildingExpansionType::BTX_GerPanzerschreckPit,
		EBuildingExpansionType::BTX_GerTwinMG42Pit,
		EBuildingExpansionType::BTX_GerLeFH18Pit,
		EBuildingExpansionType::BTX_GerSFH18Pit,
		EBuildingExpansionType::BTX_GerFlak88Pit,
		EBuildingExpansionType::BTX_GerRailPakBunker,
		EBuildingExpansionType::BTX_GerFlak88Bunker,
		EBuildingExpansionType::BTX_GerFlakvierlingBunker,
		EBuildingExpansionType::BTX_GerPZ38TBunker,
		EBuildingExpansionType::BTX_GerSupplyCrane
	};

	// The rotate keys' steps, the diagonals and an odd aim (the 260 degrees of the reported screenshot).
	const TArray<float> Yaws = {0.f, 30.f, 45.f, 90.f, 135.f, 180.f, 260.f, 315.f};
}

bool UFieldDefenseFootprintTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("FieldDefenseFootprintValidate"));
}

TStatId UFieldDefenseFootprintTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldDefenseFootprintTestSubsystem, STATGROUP_Tickables);
}

void UFieldDefenseFootprintTestSubsystem::Tick(const float DeltaTime)
{
	if (bM_IsFinished)
	{
		if (--M_ExitFramesLeft <= 0)
		{
			bM_IsFinished = false;
			FPlatformMisc::RequestExit(false, TEXT("FieldDefenseFootprintValidate"));
		}
		return;
	}
	if (not bM_HasStarted)
	{
		bM_HasStarted = TryStart();
		return;
	}
	TickCase();
}

bool UFieldDefenseFootprintTestSubsystem::TryStart()
{
	using namespace FieldDefenseFootprintTestPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return false;
	}
	// Real time: the map can start paused, and the checks need no game time to pass.
	const double NowSeconds = FPlatformTime::Seconds();
	if (M_StartSeconds < 0.0)
	{
		M_StartSeconds = NowSeconds;
	}
	const ACPPController* Controller = GetController();
	const bool bHasPreview = IsValid(Controller) && IsValid(Controller->CPPConstructionPreviewRef);
	const bool bHasSpawner = IsValid(GetAsyncSpawner());
	const float SecondsWaited = static_cast<float>(NowSeconds - M_StartSeconds);
	if (SecondsWaited < StartDelaySeconds || not bHasPreview || not bHasSpawner)
	{
		if (SecondsWaited >= M_NextWaitLogSeconds)
		{
			M_NextWaitLogSeconds = SecondsWaited + WaitLogIntervalSeconds;
			UE_LOG(LogRTSFieldDefenseFootprintTest, Display,
			       TEXT("RTS_FIELD_DEFENSE_FOOTPRINT waiting seconds=%.0f controller=%d preview=%d spawner=%d"),
			       SecondsWaited, IsValid(Controller), bHasPreview, bHasSpawner);
		}
		return false;
	}
	BuildCases();
	UE_LOG(LogRTSFieldDefenseFootprintTest, Display, TEXT("RTS_FIELD_DEFENSE_FOOTPRINT started map=%s cases=%d"),
	       *World->GetName(), M_Cases.Num());
	return true;
}

void UFieldDefenseFootprintTestSubsystem::BuildCases()
{
	using namespace FieldDefenseFootprintTestPrivate;
	for (const EBuildingExpansionType BxpType : FieldDefenseTypes)
	{
		for (const float Yaw : Yaws)
		{
			M_Cases.Add({BxpType, Yaw});
		}
	}
	// Any spot works: only the tiles relative to the snapped preview are compared, never the ground under them.
	M_Spot = FVector(0.f, 0.f, 0.f);
}

void UFieldDefenseFootprintTestSubsystem::TickCase()
{
	if (not M_Cases.IsValidIndex(M_CaseIndex))
	{
		Finish();
		return;
	}
	const FFieldDefenseFootprintTestCase Case = M_Cases[M_CaseIndex];
	switch (M_CaseStep)
	{
	case EFieldDefenseFootprintCaseStep::PlanAndReserve:
		PlanCaseAndReserve(Case);
		M_CaseStep = EFieldDefenseFootprintCaseStep::CheckReservedTiles;
		return;
	case EFieldDefenseFootprintCaseStep::CheckReservedTiles:
		CheckReservedTilesOfCase(Case);
		M_CaseStep = EFieldDefenseFootprintCaseStep::MeasureMeshCollisionTiles;
		return;
	case EFieldDefenseFootprintCaseStep::MeasureMeshCollisionTiles:
		MeasureMeshCollisionTilesOfCase(Case);
		M_CaseStep = EFieldDefenseFootprintCaseStep::PlanAndReserve;
		++M_CaseIndex;
		return;
	}
}

void UFieldDefenseFootprintTestSubsystem::PlanCaseAndReserve(const FFieldDefenseFootprintTestCase& Case)
{
	const FString TypeName = Global_GetBxpTypeEnumAsString(Case.BxpType);
	const FString CaseLabel = FString::Printf(TEXT("%s_yaw%.0f"), *TypeName, Case.Yaw);
	M_ShownTiles.Reset();
	ACPPController* Controller = GetController();
	ACPPConstructionPreview* Preview = IsValid(Controller) ? Controller->CPPConstructionPreviewRef : nullptr;
	ARTSAsyncSpawner* Spawner = GetAsyncSpawner();
	UStaticMesh* PreviewMesh = IsValid(Spawner) ? Spawner->SyncGetBuildingExpansionPreviewMesh(Case.BxpType) : nullptr;
	const FBxpConstructionRules* Rules = BxpConstructionRules::TGameBxpConstructionRules.Find(Case.BxpType);
	if (not IsValid(Preview) || not IsValid(PreviewMesh) || Rules == nullptr)
	{
		Check(false, CaseLabel + TEXT("_setup"), TEXT("no preview, preview mesh or construction rules"));
		return;
	}
	if (Case.Yaw == 0.f)
	{
		Preview->StopBuildingPreview();
		Preview->StartFieldDefensePreview(PreviewMesh, Rules->Footprint, {});
		const TSharedPtr<const FMeshFootprintMask> Mask = FMeshFootprintMaskCache::GetOrBuild(PreviewMesh);
		Check(Mask.IsValid() && Mask->bBuiltFromTriangles, TypeName + TEXT("_silhouette_from_triangles"),
		      PreviewMesh->GetName());
	}
	Preview->MapTest_SetPreviewYaw(Case.Yaw);
	float InclineDegrees = 0.f;
	Preview->MapTest_EvaluateFieldDefensePlacement(M_Spot, InclineDegrees);
	M_SnappedLocation = Preview->GetActorLocation();
	M_GridStep = Preview->MapTest_GetGridStep();
	for (const FVector2D& Center : Preview->MapTest_GetFootprintSquareCenters())
	{
		M_ShownTiles.Add(FIntPoint(FMath::RoundToInt((Center.X - M_SnappedLocation.X) / M_GridStep),
		                           FMath::RoundToInt((Center.Y - M_SnappedLocation.Y) / M_GridStep)));
	}
	const UStaticMeshComponent* MeshComponent = Preview->MapTest_GetPreviewMeshComponent();
	const float MeshYaw = IsValid(MeshComponent) ? MeshComponent->GetComponentRotation().Yaw : 0.f;
	UE_LOG(LogRTSFieldDefenseFootprintTest, Display,
	       TEXT("RTS_FIELD_DEFENSE_FOOTPRINT TILES bxp=%s mesh=%s yaw=%.1f mesh_yaw=%.2f step=%.2f count=%d tiles=%s"),
	       *TypeName, *PreviewMesh->GetName(), Case.Yaw, MeshYaw, M_GridStep, M_ShownTiles.Num(),
	       *TilesToString(M_ShownTiles));
	Check(M_ShownTiles.Num() > 0, CaseLabel + TEXT("_has_tiles"), TEXT(""));
	M_PlannedPreview = Preview->CreateFieldDefenseStaticPreview();
	Check(M_PlannedPreview.IsValid(), CaseLabel + TEXT("_planned_preview"), TEXT(""));
}

void UFieldDefenseFootprintTestSubsystem::CheckReservedTilesOfCase(const FFieldDefenseFootprintTestCase& Case)
{
	const FString CaseLabel = FString::Printf(TEXT("%s_yaw%.0f"), *Global_GetBxpTypeEnumAsString(Case.BxpType),
	                                          Case.Yaw);
	AStaticPreviewMesh* Planned = M_PlannedPreview.Get();
	if (not IsValid(Planned))
	{
		return;
	}
	// By the grid overlay's rule: the blockers count, the mesh (whose collision still overlaps the placement channel)
	// must not; any tile it touched would show up here too.
	const TSet<FIntPoint> ReservedTiles = GetTilesTakenUpForPlacement(*GetWorld(), *Planned, M_SnappedLocation,
	                                                                  M_GridStep);
	const TSet<FIntPoint> NotReserved = M_ShownTiles.Difference(ReservedTiles);
	const TSet<FIntPoint> ReservedButNotShown = ReservedTiles.Difference(M_ShownTiles);
	Check(NotReserved.Num() == 0 && ReservedButNotShown.Num() == 0, CaseLabel + TEXT("_reserves_exactly_shown_tiles"),
	      FString::Printf(TEXT("shown=%d reserved=%d not_reserved=%s reserved_not_shown=%s"), M_ShownTiles.Num(),
	                      ReservedTiles.Num(), *TilesToString(NotReserved), *TilesToString(ReservedButNotShown)));
}

void UFieldDefenseFootprintTestSubsystem::MeasureMeshCollisionTilesOfCase(const FFieldDefenseFootprintTestCase& Case)
{
	AStaticPreviewMesh* Planned = M_PlannedPreview.Get();
	if (not IsValid(Planned))
	{
		return;
	}
	const UStaticMeshComponent* PlannedMesh = Planned->GetPreviewMeshComponent();
	const TSet<FIntPoint> MeshTiles = GetTilesWithOverlap(*GetWorld(), M_SnappedLocation, M_GridStep,
		[PlannedMesh](const UPrimitiveComponent* Component) { return Component == PlannedMesh; });
	// Informational: what the mesh's collision alone would take up without the tile reservation.
	UE_LOG(LogRTSFieldDefenseFootprintTest, Display,
	       TEXT("RTS_FIELD_DEFENSE_FOOTPRINT MESH_COLLISION bxp=%s yaw=%.1f count=%d outside_footprint=%s inside_unused=%d"),
	       *Global_GetBxpTypeEnumAsString(Case.BxpType), Case.Yaw, MeshTiles.Num(),
	       *TilesToString(MeshTiles.Difference(M_ShownTiles)), M_ShownTiles.Difference(MeshTiles).Num());
	Planned->Destroy();
	M_PlannedPreview.Reset();
}

TSet<FIntPoint> UFieldDefenseFootprintTestSubsystem::GetTilesTakenUpForPlacement(
	const UWorld& World,
	const AActor& Owner,
	const FVector& TileOrigin,
	const float GridStep)
{
	return GetTilesWithOverlap(World, TileOrigin, GridStep, [&Owner](const UPrimitiveComponent* Component)
	{
		return Component->GetOwner() == &Owner && FPlacementTileReservation::CountsForPlacement(Component);
	});
}

TSet<FIntPoint> UFieldDefenseFootprintTestSubsystem::GetTilesWithOverlap(
	const UWorld& World,
	const FVector& TileOrigin,
	const float GridStep,
	const TFunctionRef<bool(const UPrimitiveComponent*)> Counts)
{
	using namespace FieldDefenseFootprintTestPrivate;
	TSet<FIntPoint> Tiles;
	if (GridStep <= KINDA_SMALL_NUMBER)
	{
		return Tiles;
	}
	const float HalfTile = GridStep * 0.5f - TileQueryShrink;
	const FCollisionShape TileShape = FCollisionShape::MakeBox(FVector(HalfTile, HalfTile, TileQueryHalfHeight));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FieldDefenseFootprintTileQuery), false);
	Params.bFindInitialOverlaps = true;
	for (int32 TileY = -TileSearchRadius; TileY <= TileSearchRadius; ++TileY)
	{
		for (int32 TileX = -TileSearchRadius; TileX <= TileSearchRadius; ++TileX)
		{
			const FVector TileCenter = TileOrigin + FVector(TileX * GridStep, TileY * GridStep,
			                                               TileQueryHeightAboveSpot);
			TArray<FOverlapResult> Overlaps;
			World.OverlapMultiByChannel(Overlaps, TileCenter, FQuat::Identity, COLLISION_OBJ_BUILDING_PLACEMENT,
			                            TileShape, Params);
			const bool bTouched = Overlaps.ContainsByPredicate([&Counts](const FOverlapResult& Overlap)
			{
				const UPrimitiveComponent* Component = Overlap.GetComponent();
				return IsValid(Component) && Counts(Component);
			});
			if (bTouched)
			{
				Tiles.Add(FIntPoint(TileX, TileY));
			}
		}
	}
	return Tiles;
}

void UFieldDefenseFootprintTestSubsystem::Check(const bool bPassed, const FString& Label, const FString& Details)
{
	if (not bPassed)
	{
		++M_FailedCheckCount;
	}
	UE_LOG(LogRTSFieldDefenseFootprintTest, Display, TEXT("RTS_FIELD_DEFENSE_FOOTPRINT CHECK %s %s %s"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), *Label, *Details);
}

void UFieldDefenseFootprintTestSubsystem::Finish()
{
	using namespace FieldDefenseFootprintTestPrivate;
	ACPPController* Controller = GetController();
	if (IsValid(Controller) && IsValid(Controller->CPPConstructionPreviewRef))
	{
		Controller->CPPConstructionPreviewRef->StopBuildingPreview();
	}
	UE_LOG(LogRTSFieldDefenseFootprintTest, Display, TEXT("RTS_FIELD_DEFENSE_FOOTPRINT RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
	bM_IsFinished = true;
	M_ExitFramesLeft = FramesBeforeExit;
}

ACPPController* UFieldDefenseFootprintTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

ARTSAsyncSpawner* UFieldDefenseFootprintTestSubsystem::GetAsyncSpawner() const
{
	const ACPPController* Controller = GetController();
	if (IsValid(Controller) && IsValid(Controller->GetRTSAsyncSpawner()))
	{
		return Controller->GetRTSAsyncSpawner();
	}
	return FRTS_Statics::GetAsyncSpawner(GetWorld());
}

FString UFieldDefenseFootprintTestSubsystem::TilesToString(const TSet<FIntPoint>& Tiles)
{
	TArray<FIntPoint> Sorted = Tiles.Array();
	Sorted.Sort([](const FIntPoint& Left, const FIntPoint& Right)
	{
		return Left.Y != Right.Y ? Left.Y < Right.Y : Left.X < Right.X;
	});
	TArray<FString> Parts;
	for (const FIntPoint& Tile : Sorted)
	{
		Parts.Add(FString::Printf(TEXT("%d:%d"), Tile.X, Tile.Y));
	}
	return FString::Join(Parts, TEXT(","));
}

#else

bool UFieldDefenseFootprintTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UFieldDefenseFootprintTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UFieldDefenseFootprintTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldDefenseFootprintTestSubsystem, STATGROUP_Tickables);
}

#endif
