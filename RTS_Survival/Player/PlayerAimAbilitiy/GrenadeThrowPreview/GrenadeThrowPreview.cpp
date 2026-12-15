// Copyright (C) Bas Blokzijl - All rights reserved.

#include "GrenadeThrowPreview.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderDeveloperSettings.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace GrenadeThrowPreviewPrivate
{
	// Enough for a few selected squads with two throwers each; a larger selection grows the pool once.
	constexpr int32 PreloadedPoseCount = 8;

	// Dashes of the run path, lifted off the navmesh so the ground does not swallow them.
	constexpr float PathHeightAboveGround = 25.f;
	constexpr float DashLength = 45.f;
	constexpr float DashGap = 35.f;
	constexpr float DashThickness = 5.f;
	const FLinearColor DashColor(1.0f, 0.78f, 0.25f);

	// An instance that shows nothing: no size, so it draws no pixel wherever it is.
	const FTransform ParkedInstanceTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);

	FBatchedLine MakeDash(const FVector& Start, const FVector& End)
	{
		// A life time of zero keeps the line until the batch is flushed.
		constexpr float LifeTimeUntilFlushed = 0.f;
		return FBatchedLine(Start, End, DashColor, LifeTimeUntilFlushed, DashThickness, SDPG_World);
	}

	UStaticMesh* LoadThrowerPoseMesh(const URTSCoverFinderDeveloperSettings& Settings)
	{
		if (UStaticMesh* ThrowMesh = Settings.M_PreviewStanceGrenadeThrow.LoadSynchronous())
		{
			return ThrowMesh;
		}
		RTSFunctionLibrary::ReportError(
			"Grenade throw preview has no throw stance mesh; showing the no-cover stance instead."
			"\n Bake it with RTS.GrenadePreview.BakeThrowStance or set it in Project Settings > Cover Finder.");
		return Settings.M_PreviewStanceNoCover.LoadSynchronous();
	}
}

void FGrenadeThrowPreview::Setup(UWorld& World)
{
	Destroy();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_PreviewActor = World.SpawnActor<AActor>(SpawnParameters);
	if (IsValid(M_PreviewActor))
	{
		SetupThrowerPoses(*M_PreviewActor);
	}
	SetupPathLines(World);
	bM_IsVisible = false;
}

void FGrenadeThrowPreview::SetupThrowerPoses(AActor& Owner)
{
	using namespace GrenadeThrowPreviewPrivate;
	const URTSCoverFinderDeveloperSettings* Settings = URTSCoverFinderDeveloperSettings::Get();
	UStaticMesh* PoseMesh = IsValid(Settings) ? LoadThrowerPoseMesh(*Settings) : nullptr;
	if (not IsValid(PoseMesh))
	{
		return;
	}
	M_PoseYawOffsetDegrees = Settings->M_PreviewStanceYawOffsetDegrees;
	M_ThrowerPoses = NewObject<UInstancedStaticMeshComponent>(&Owner);
	M_ThrowerPoses->SetStaticMesh(PoseMesh);
	M_ThrowerPoses->SetMobility(EComponentMobility::Movable);
	// Purely something to look at: nothing may bump into it, path around it, select it or be shadowed by it.
	M_ThrowerPoses->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_ThrowerPoses->SetGenerateOverlapEvents(false);
	M_ThrowerPoses->SetCanEverAffectNavigation(false);
	M_ThrowerPoses->SetCastShadow(false);
	M_ThrowerPoses->bReceivesDecals = false;
	M_ThrowerPoses->bSelectable = false;
	M_ThrowerPoses->SetVisibility(false);
	// Not attached to anything: instances are placed in world space.
	M_ThrowerPoses->RegisterComponent();
	TArray<FTransform> ParkedTransforms;
	ParkedTransforms.Init(ParkedInstanceTransform, PreloadedPoseCount);
	M_ThrowerPoses->AddInstances(ParkedTransforms, false, true);
}

void FGrenadeThrowPreview::SetupPathLines(UWorld& World)
{
	M_PathLines = NewObject<ULineBatchComponent>(&World);
	if (not IsValid(M_PathLines))
	{
		return;
	}
	// The dashes span the map and change while the cursor moves; a fixed giant bounds avoids recomputing it.
	M_PathLines->bCalculateAccurateBounds = false;
	M_PathLines->RegisterComponentWithWorld(&World);
}

void FGrenadeThrowPreview::Destroy()
{
	if (IsValid(M_PathLines))
	{
		M_PathLines->DestroyComponent();
	}
	M_PathLines = nullptr;
	if (IsValid(M_ThrowerPoses))
	{
		M_ThrowerPoses->DestroyComponent();
	}
	M_ThrowerPoses = nullptr;
	if (IsValid(M_PreviewActor))
	{
		M_PreviewActor->Destroy();
	}
	M_PreviewActor = nullptr;
	M_ShownPoseCount = 0;
	bM_IsVisible = false;
}

void FGrenadeThrowPreview::Show(const TArray<FGrenadeThrowPreviewSquad>& Squads, const FVector& TargetLocation)
{
	if (Squads.IsEmpty())
	{
		Hide();
		return;
	}
	TArray<FBatchedLine> PathLines;
	TArray<FTransform> PoseTransforms;
	for (const FGrenadeThrowPreviewSquad& Squad : Squads)
	{
		AddDashedPath(Squad.PathPoints, PathLines);
		for (const FVector& ThrowerLocation : Squad.ThrowerLocations)
		{
			const float YawToTarget = (TargetLocation - ThrowerLocation).GetSafeNormal2D().Rotation().Yaw;
			PoseTransforms.Emplace(FRotator(0.f, YawToTarget + M_PoseYawOffsetDegrees, 0.f), ThrowerLocation);
		}
	}
	if (GetIsValidPathLines())
	{
		M_PathLines->Flush();
		M_PathLines->DrawLines(PathLines);
	}
	ApplyPoseTransforms(PoseTransforms);
	if (IsValid(M_ThrowerPoses))
	{
		M_ThrowerPoses->SetVisibility(true);
	}
	bM_IsVisible = true;
}

void FGrenadeThrowPreview::Hide()
{
	if (not bM_IsVisible)
	{
		return;
	}
	bM_IsVisible = false;
	if (GetIsValidPathLines())
	{
		M_PathLines->Flush();
	}
	// Nullable by design: without a pose mesh (already reported in Setup) only the path is shown.
	if (IsValid(M_ThrowerPoses))
	{
		M_ThrowerPoses->SetVisibility(false);
	}
}

int32 FGrenadeThrowPreview::GetShownDashCount() const
{
	return bM_IsVisible && IsValid(M_PathLines) ? M_PathLines->BatchedLines.Num() : 0;
}

bool FGrenadeThrowPreview::TryGetShownThrowerTransform(const int32 ShownIndex, FTransform& OutTransform) const
{
	if (ShownIndex < 0 || ShownIndex >= GetShownThrowerCount() || not IsValid(M_ThrowerPoses))
	{
		return false;
	}
	return M_ThrowerPoses->GetInstanceTransform(ShownIndex, OutTransform, true);
}

void FGrenadeThrowPreview::ApplyPoseTransforms(const TArray<FTransform>& Transforms)
{
	using namespace GrenadeThrowPreviewPrivate;
	if (not IsValid(M_ThrowerPoses))
	{
		return;
	}
	const int32 MissingInstanceCount = Transforms.Num() - M_ThrowerPoses->GetInstanceCount();
	if (MissingInstanceCount > 0)
	{
		TArray<FTransform> ParkedTransforms;
		ParkedTransforms.Init(ParkedInstanceTransform, MissingInstanceCount);
		M_ThrowerPoses->AddInstances(ParkedTransforms, false, true);
	}
	// Only the instances that show a thrower now or did a moment ago are written; the rest stay parked.
	TArray<FTransform> UpdatedTransforms = Transforms;
	for (int32 InstanceIndex = Transforms.Num(); InstanceIndex < M_ShownPoseCount; ++InstanceIndex)
	{
		UpdatedTransforms.Add(ParkedInstanceTransform);
	}
	if (not UpdatedTransforms.IsEmpty())
	{
		M_ThrowerPoses->BatchUpdateInstancesTransforms(0, UpdatedTransforms, true, false, true);
	}
	// Moved instances do not move the component's bounds, and bounds left around parked instances get it culled.
	M_ThrowerPoses->UpdateBounds();
	M_ThrowerPoses->MarkRenderStateDirty();
	M_ShownPoseCount = Transforms.Num();
}

void FGrenadeThrowPreview::AddDashedPath(const TArray<FVector>& PathPoints, TArray<FBatchedLine>& OutLines) const
{
	using namespace GrenadeThrowPreviewPrivate;
	const FVector HeightOffset = FVector::UpVector * PathHeightAboveGround;
	// Carried across path corners, so the dashes keep their rhythm instead of restarting at every corner.
	float PatternPosition = 0.f;
	for (int32 PointIndex = 1; PointIndex < PathPoints.Num(); ++PointIndex)
	{
		AddDashedSegment(PathPoints[PointIndex - 1] + HeightOffset, PathPoints[PointIndex] + HeightOffset,
		                 PatternPosition, OutLines);
	}
}

void FGrenadeThrowPreview::AddDashedSegment(const FVector& SegmentStart, const FVector& SegmentEnd,
                                            float& InOutPatternPosition, TArray<FBatchedLine>& OutLines)
{
	using namespace GrenadeThrowPreviewPrivate;
	const float SegmentLength = FVector::Dist(SegmentStart, SegmentEnd);
	if (SegmentLength <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector Direction = (SegmentEnd - SegmentStart) / SegmentLength;
	float Covered = 0.f;
	while (Covered < SegmentLength)
	{
		const bool bInDash = InOutPatternPosition < DashLength;
		const float LeftInPhase = bInDash
			                          ? DashLength - InOutPatternPosition
			                          : DashLength + DashGap - InOutPatternPosition;
		const float Step = FMath::Min(LeftInPhase, SegmentLength - Covered);
		if (bInDash)
		{
			OutLines.Add(MakeDash(SegmentStart + Direction * Covered, SegmentStart + Direction * (Covered + Step)));
		}
		Covered += Step;
		InOutPatternPosition = FMath::Fmod(InOutPatternPosition + Step, DashLength + DashGap);
	}
}

bool FGrenadeThrowPreview::GetIsValidPathLines() const
{
	if (IsValid(M_PathLines))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("FGrenadeThrowPreview has no path renderer; Setup was not called with a world."
		"\n At function: FGrenadeThrowPreview::GetIsValidPathLines");
	return false;
}

bool GrenadeThrowPreviewPlanning::TryPlanSquad(ASquadController& Squad, const EGrenadeAbilityType GrenadeType,
                                               const FVector& TargetLocation, FGrenadeThrowPreviewSquad& OutSquad)
{
	OutSquad.PathPoints.Reset();
	OutSquad.ThrowerLocations.Reset();
	const UGrenadeComponent* GrenadeComponent = FAbilityHelpers::GetGrenadeAbilityCompOfType(GrenadeType, &Squad);
	if (not IsValid(GrenadeComponent) || not GrenadeComponent->GetCanThrowGrenadeNow())
	{
		return false;
	}
	FVector ThrowLocation;
	if (not GrenadeComponent->GetMustMoveToThrow(TargetLocation, ThrowLocation))
	{
		// In range: the squad throws from where it stands, which the aim reticle already shows.
		return false;
	}
	if (not Squad.TryGetAbilityMovePathPoints(ThrowLocation, OutSquad.PathPoints))
	{
		OutSquad.PathPoints = {Squad.GetActorLocation(), ThrowLocation};
	}
	if (GrenadeType == EGrenadeAbilityType::BreachCharge)
	{
		// The path ends at the reticle. A planted charge needs no throwing pose.
		return true;
	}
	// The first valid soldiers throw, in the same order the grenade component picks them.
	const FVector SquadPathEnd = OutSquad.PathPoints.Last();
	const int32 ThrowerCount = FMath::Min(GrenadeComponent->GetSquadUnitsThrowing(), Squad.GetSquadUnitsChecked().Num());
	for (int32 ThrowerOrder = 0; ThrowerOrder < ThrowerCount; ++ThrowerOrder)
	{
		OutSquad.ThrowerLocations.Add(Squad.GetPredictedAbilityMoveDestination(SquadPathEnd, ThrowerOrder));
	}
	return true;
}
