// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlacementTileReservation.h"

#include "Components/BoxComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

const FName FPlacementTileReservation::ReservesByTilesActorTag(TEXT("RTS_ReservesPlacementByTiles"));
const FName FPlacementTileReservation::TileBlockerComponentTag(TEXT("RTS_PlacementTileBlocker"));

bool FPlacementTileReservation::Reserve(
	AActor& Owner,
	USceneComponent* AttachParent,
	const TArray<FVector2D>& TileCenters,
	const float TileStep,
	const float CenterHeight,
	TArray<TObjectPtr<UBoxComponent>>& OutBlockers)
{
	Release(Owner, OutBlockers);
	if (TileCenters.Num() == 0 || TileStep <= KINDA_SMALL_NUMBER)
	{
		RTSFunctionLibrary::ReportError("Cannot reserve an empty set of placement tiles for: " + Owner.GetName());
		return false;
	}
	using namespace DeveloperSettings::GamePlay::Construction::FieldDefense;
	for (const FBox2D& Run : MergeTilesIntoRowRuns(TileCenters, TileStep))
	{
		const FName BlockerName = MakeUniqueObjectName(&Owner, UBoxComponent::StaticClass(), TEXT("PlacementTileBlocker"));
		UBoxComponent* Blocker = CreateBlocker(Owner, AttachParent, BlockerName);
		if (not IsValid(Blocker))
		{
			Release(Owner, OutBlockers);
			return false;
		}
		const FVector2D HalfSize = Run.GetExtent();
		Blocker->SetWorldLocationAndRotation(
			FVector(Run.GetCenter().X, Run.GetCenter().Y, CenterHeight), FRotator::ZeroRotator);
		Blocker->SetBoxExtent(FVector(
			FMath::Max(1.f, HalfSize.X - PlannedFootprintBlockerInset),
			FMath::Max(1.f, HalfSize.Y - PlannedFootprintBlockerInset),
			PlannedFootprintBlockerHalfHeight));
		OutBlockers.Add(Blocker);
	}
	Owner.Tags.AddUnique(ReservesByTilesActorTag);
	return true;
}

void FPlacementTileReservation::Release(AActor& Owner, TArray<TObjectPtr<UBoxComponent>>& InOutBlockers)
{
	for (const TObjectPtr<UBoxComponent>& Blocker : InOutBlockers)
	{
		if (IsValid(Blocker))
		{
			Blocker->DestroyComponent();
		}
	}
	InOutBlockers.Reset();
	Owner.Tags.Remove(ReservesByTilesActorTag);
}

UBoxComponent* FPlacementTileReservation::CreateBlocker(
	AActor& Owner,
	USceneComponent* AttachParent,
	const FName BlockerName)
{
	UBoxComponent* Blocker = NewObject<UBoxComponent>(&Owner, BlockerName);
	if (not IsValid(Blocker))
	{
		RTSFunctionLibrary::ReportError("Failed to create a placement tile blocker for: " + Owner.GetName());
		return nullptr;
	}
	Blocker->SetupAttachment(AttachParent ? AttachParent : Owner.GetRootComponent());
	// The tiles lie on the world aligned building grid, so the box must not turn with its owner.
	Blocker->SetUsingAbsoluteRotation(true);
	Blocker->SetHiddenInGame(true);
	Blocker->SetCanEverAffectNavigation(false);
	Blocker->SetGenerateOverlapEvents(false);
	Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Blocker->SetCollisionObjectType(COLLISION_OBJ_BUILDING_PLACEMENT);
	Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	// The grid overlay counts every component that overlaps this channel as an occupied tile.
	Blocker->SetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT, ECR_Overlap);
	Blocker->ComponentTags.Add(TileBlockerComponentTag);
	Blocker->RegisterComponent();
	return Blocker;
}

bool FPlacementTileReservation::CountsForPlacement(const UPrimitiveComponent* Component)
{
	if (not IsValid(Component))
	{
		return false;
	}
	const AActor* Owner = Component->GetOwner();
	if (not IsValid(Owner) || not Owner->ActorHasTag(ReservesByTilesActorTag))
	{
		return true;
	}
	return Component->ComponentHasTag(TileBlockerComponentTag);
}

TArray<FBox2D> FPlacementTileReservation::MergeTilesIntoRowRuns(const TArray<FVector2D>& TileCenters, const float TileStep)
{
	TArray<FVector2D> SortedCenters = TileCenters;
	// Row by row (grid row index), then along the row.
	SortedCenters.Sort([TileStep](const FVector2D& Left, const FVector2D& Right)
	{
		const int64 LeftRow = FMath::RoundToInt64(Left.Y / TileStep);
		const int64 RightRow = FMath::RoundToInt64(Right.Y / TileStep);
		return LeftRow != RightRow ? LeftRow < RightRow : Left.X < Right.X;
	});
	const double HalfStep = TileStep * 0.5;
	// Neighbours in a row are one step apart; anything clearly further starts a new run.
	const double NeighbourTolerance = TileStep * 0.25;
	TArray<FBox2D> Runs;
	for (const FVector2D& Center : SortedCenters)
	{
		const FBox2D TileBox(Center - FVector2D(HalfStep), Center + FVector2D(HalfStep));
		if (Runs.Num() > 0)
		{
			FBox2D& LastRun = Runs.Last();
			const bool bSameRow = FMath::IsNearlyEqual(LastRun.GetCenter().Y, Center.Y, NeighbourTolerance);
			const bool bTouches = FMath::IsNearlyEqual(LastRun.Max.X + HalfStep, Center.X, NeighbourTolerance);
			if (bSameRow && bTouches)
			{
				LastRun += TileBox;
				continue;
			}
		}
		Runs.Add(TileBox);
	}
	return Runs;
}
