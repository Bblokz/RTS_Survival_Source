// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FieldTrenchPlacementComponent.h"

#include "Algo/Reverse.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorSubsystem.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/BuildRadiusPlacementRules/BuildRadiusPlacementRules.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/W_PlacementPanel.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/RTSComponents/RadiusComp/RadiusComp.h"

namespace FieldTrenchPlacementPrivate
{
	// The local player; trenches are only laid out by the player.
	constexpr int32 PlayerOwnedTeam = 1;
	// Shortening a plan to the buildable part of it rarely takes more than two tries (cut at the bad piece, then
	// once more when the end cap lands on the same bad ground); the rest is headroom for winding drags.
	constexpr int32 MaximumShortenAttempts = 8;
	// Lengths are summed from floats; the shortened plan must still have room for the pieces it keeps.
	constexpr float LengthTolerance = 1.0f;
	// A short trench turns to the mouse once the mouse is this far from the start; closer, a shaking hand would
	// spin it round.
	constexpr float MinimumShortTrenchAimCm = 25.0f;
	// From the camera's forward to screen right.
	constexpr float ScreenRightYawOffsetDegrees = 90.0f;
	// The engine's sphere mesh is this wide at scale 1.
	constexpr float MarkerMeshDiameter = 100.0f;
	const FName PlacementOkayParameter(TEXT("PlacementOkay"));
	const TCHAR* const DefaultAnchorMarkerMesh = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const DefaultAnchorMarkerMaterial =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev.MI_ConstructionPrev");

	FVector2D GetYawDirection(const float YawDegrees)
	{
		const float YawRadians = FMath::DegreesToRadians(YawDegrees);
		return FVector2D(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	}
}

UFieldTrenchPlacementComponent::UFieldTrenchPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// The C++ class has the trench collision and the construction preview ghost; a Blueprint may be set instead.
	TrenchClass = ARTSFieldTrench::StaticClass();
	static ConstructorHelpers::FObjectFinder<UStaticMesh> EngineSphere(
		FieldTrenchPlacementPrivate::DefaultAnchorMarkerMesh);
	if (EngineSphere.Succeeded())
	{
		AnchorMarkerMesh = EngineSphere.Object;
	}
	AnchorMarkerMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(FieldTrenchPlacementPrivate::DefaultAnchorMarkerMaterial));
}

void UFieldTrenchPlacementComponent::StartPlacement(
	UTrainerComponent* Trainer,
	const TMap<ERTSResourceType, int32>& CostPerPiece,
	const TArray<URadiusComp*>& BuildRadii)
{
	CancelPlacement();
	M_Trainer = Trainer;
	M_CostPerPiece = CostPerPiece;
	M_BuildRadii.Reset();
	for (URadiusComp* BuildRadius : BuildRadii)
	{
		M_BuildRadii.Add(BuildRadius);
	}
	M_Phase = EFieldTrenchPlacementPhase::Hovering;
	SetComponentTickEnabled(true);
	// Shown at once, not only from the next tick.
	UpdateHover();
	UpdatePlacementPanel(0.f);
}

bool UFieldTrenchPlacementComponent::OnPrimaryClick(const FVector& ClickedLocation)
{
	using namespace FieldTrenchPlacementPrivate;
	ACPPController* PlayerController = GetPlayerController();
	if (not GetIsPlacing() || not IsValid(PlayerController))
	{
		return true;
	}
	if (M_Phase == EFieldTrenchPlacementPhase::Hovering)
	{
		return BeginDrawing(ClickedLocation, *PlayerController);
	}
	if (not IsValid(M_PreviewTrench))
	{
		return true;
	}
	UpdateDrawing();
	if (M_PlannedPieces.IsEmpty())
	{
		// Nothing of it lies where the player may build.
		PlayerController->DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	// The trench claims the anchor its plan starts at.
	FRTSPlayerCommand StartTrenchCommand;
	StartTrenchCommand.Type = ERTSPlayerCommandType::StartFieldTrench;
	StartTrenchCommand.Target.Actor = M_PreviewTrench.Get();
	StartTrenchCommand.OwningPlayer = PlayerOwnedTeam;
	StartTrenchCommand.ResourceCosts = M_CostPerPiece;
	FRTSPlayerCommandResult StartTrenchResult;
	FRTSPlayerCommandRouter::Submit(*PlayerController, StartTrenchCommand, StartTrenchResult);
	M_LastConfirmedTrench = M_PreviewTrench;
	// Handed over: the trench digs itself from here on and must outlive the placement.
	M_PreviewTrench = nullptr;
	ResetPlacement();
	return true;
}

bool UFieldTrenchPlacementComponent::GetIsDrawing() const
{
	return M_Phase == EFieldTrenchPlacementPhase::Drawing && IsValid(M_PreviewTrench);
}

void UFieldTrenchPlacementComponent::CancelPlacement()
{
	if (IsValid(M_PreviewTrench))
	{
		M_PreviewTrench->Destroy();
	}
	M_PreviewTrench = nullptr;
	ResetPlacement();
}

void UFieldTrenchPlacementComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsPlacing())
	{
		SetComponentTickEnabled(false);
		return;
	}
	const UTrainerComponent* Trainer = M_Trainer.Get();
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain())
	{
		// The HQ died or packed up while the player was laying the trench out.
		if (ACPPController* PlayerController = GetPlayerController())
		{
			PlayerController->StopFieldTrenchPlacement();
		}
		else
		{
			CancelPlacement();
		}
		return;
	}
	if (M_Phase == EFieldTrenchPlacementPhase::Hovering)
	{
		UpdateHover();
	}
	else if (GetIsDrawing())
	{
		UpdateDrawing();
	}
	UpdatePlacementPanel(DeltaTime);
}

void UFieldTrenchPlacementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(M_AnchorMarkerHost))
	{
		M_AnchorMarkerHost->Destroy();
	}
	M_AnchorMarkerHost = nullptr;
	M_AnchorMarkerComponents.Reset();
	M_ShownAnchorMarkers.Reset();
	Super::EndPlay(EndPlayReason);
}

ACPPController* UFieldTrenchPlacementComponent::GetPlayerController() const
{
	return Cast<ACPPController>(GetOwner());
}

bool UFieldTrenchPlacementComponent::TryGetCursorGround(FVector& OutGround) const
{
#if RTS_WITH_MAP_TESTS
	if (M_MapTestCursorOverride.IsSet())
	{
		OutGround = M_MapTestCursorOverride.GetValue();
		return true;
	}
#endif
	const ACPPController* PlayerController = GetPlayerController();
	if (not IsValid(PlayerController))
	{
		return false;
	}
	bool bIsValidCursor = false;
	OutGround = PlayerController->GetCursorWorldPosition(DeveloperSettings::UIUX::SightDistanceMouse, bIsValidCursor);
	return bIsValidCursor;
}

bool UFieldTrenchPlacementComponent::GetIsWithinBuildRadii(const FVector& Location) const
{
	for (const TWeakObjectPtr<URadiusComp>& BuildRadius : M_BuildRadii)
	{
		const URadiusComp* RadiusComp = BuildRadius.Get();
		// Barriers may go further out than buildings so they fit in front of them; the zone shows this larger radius.
		if (IsValid(RadiusComp) && IsValid(RadiusComp->GetOwner()) &&
			FBuildRadiusPlacementRules::GetIsBarrierLocationInRadius(Location,
			                                                         RadiusComp->GetOwner()->GetActorLocation(),
			                                                         RadiusComp->GetRadius()))
		{
			return true;
		}
	}
	return false;
}

bool UFieldTrenchPlacementComponent::EnsurePreviewTrench(const FVector& SpawnLocation)
{
	if (IsValid(M_PreviewTrench))
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	UClass* SpawnClass = TrenchClass.LoadSynchronous();
	if (not IsValid(SpawnClass))
	{
		SpawnClass = ARTSFieldTrench::StaticClass();
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_PreviewTrench = World->SpawnActor<ARTSFieldTrench>(SpawnClass, FTransform(SpawnLocation), SpawnParameters);
	if (not IsValid(M_PreviewTrench))
	{
		return false;
	}
	// The player's HQ trench is always the German one, whatever kit a Blueprint set as TrenchClass carries; set
	// before any piece exists, so every piece is made from the German meshes. The Soviet AI lays its own trenches.
	M_PreviewTrench->SetKit(EFieldTrenchKit::German);
	return true;
}

bool UFieldTrenchPlacementComponent::BeginDrawing(const FVector& ClickedLocation, ACPPController& PlayerController)
{
	const FFieldTrenchAnchorHandle StartAnchor = FindAnchorNear(FVector2D(ClickedLocation), FFieldTrenchAnchorHandle());
	const FVector StartLocation = GetAnchorOrFallbackLocation(StartAnchor, ClickedLocation);
	if (GetHasRadiiConstraint() && not GetIsWithinBuildRadii(StartLocation))
	{
		PlayerController.DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	if (not EnsurePreviewTrench(StartLocation))
	{
		return true;
	}
	// The pieces are laid in world space; the plan is laid again below, after the actor moved to the start.
	M_PreviewTrench->SetActorLocation(StartLocation);
	M_DragPath = {FVector2D(StartLocation)};
	M_LastPlanPath.Reset();
	M_StartAnchor = StartAnchor;
	M_EndAnchor.Reset();
	M_LastPlanAnchor.Reset();
	M_StartHeight = StartLocation.Z;
	M_PlannedPieces.Reset();
	M_Phase = EFieldTrenchPlacementPhase::Drawing;
	// The short trench the hover showed stays up instead of vanishing for a frame.
	UpdateDrawing();
	return false;
}

void UFieldTrenchPlacementComponent::UpdateHover()
{
	FVector CursorGround;
	if (not TryGetCursorGround(CursorGround))
	{
		return;
	}
	// Exactly what a click here would start: on the anchor the click snaps to, or at the mouse.
	M_StartAnchor = FindAnchorNear(FVector2D(CursorGround), FFieldTrenchAnchorHandle());
	const FVector StartLocation = GetAnchorOrFallbackLocation(M_StartAnchor, CursorGround);
	if (not EnsurePreviewTrench(StartLocation))
	{
		return;
	}
	M_StartHeight = StartLocation.Z;
	M_ShortTrenchDirection = GetScreenRightDirection();
	ShowPlan({FVector2D(StartLocation)}, M_StartAnchor, false);
	UpdateAnchorMarkers(FVector2D(CursorGround));
}

void UFieldTrenchPlacementComponent::UpdateDrawing()
{
	FVector CursorGround;
	TArray<FVector2D> PlanPath = M_DragPath;
	if (TryGetCursorGround(CursorGround))
	{
		const FVector2D Cursor(CursorGround);
		if (FVector2D::Distance(M_DragPath.Last(), Cursor) >= PathPointSpacing)
		{
			M_DragPath.Add(Cursor);
			PlanPath = M_DragPath;
		}
		else if (not Cursor.Equals(PlanPath.Last()))
		{
			// Between recorded steps the trench still reaches to the mouse. A doubled point would stall the planner.
			PlanPath.Add(Cursor);
		}
	}
	if (M_StartAnchor.IsSet() && not GetIsAnchorFree(M_StartAnchor))
	{
		// Its owner went while the trench was laid out; the trench starts with a cap where it was.
		M_StartAnchor.Reset();
	}
	M_EndAnchor = M_StartAnchor.IsSet() ? FFieldTrenchAnchorHandle() : FindAnchorNear(PlanPath.Last(), M_EndAnchor);
	// A trench is planned from its anchor out, so it fits the anchor exactly; joined at the end, it is planned
	// from there back to the first click.
	const bool bIsJoinedAtEnd = M_EndAnchor.IsSet();
	const FVector2D MouseLocation = PlanPath.Last();
	ShowPlan(MoveTemp(PlanPath), bIsJoinedAtEnd ? M_EndAnchor : M_StartAnchor, bIsJoinedAtEnd);
	UpdateAnchorMarkers(MouseLocation);
}

void UFieldTrenchPlacementComponent::ShowPlan(
	TArray<FVector2D> PlanPath,
	const FFieldTrenchAnchorHandle& PlanAnchor,
	const bool bIsJoinedAtEnd)
{
	if (PlanPath.IsEmpty() || not IsValid(M_PreviewTrench))
	{
		return;
	}
	FFieldTrenchPlanOptions Options;
	StartPathOnAnchor(PlanPath, Options, PlanAnchor, bIsJoinedAtEnd);
	ExtendToMinimumShownLength(PlanPath, Options);
	if (PlanPath == M_LastPlanPath && PlanAnchor == M_LastPlanAnchor)
	{
		return;
	}
	M_LastPlanPath = PlanPath;
	M_LastPlanAnchor = PlanAnchor;
	M_PreviewTrench->SetStartAnchor(PlanAnchor);
	M_PlannedPieces = PlanBuildableTrench(PlanPath, Options);
	if (not M_PlannedPieces.IsEmpty())
	{
		M_PreviewTrench->SetPlannedPieces(M_PlannedPieces);
		M_PreviewTrench->SetPlanIsValid(true);
		return;
	}
	// Nothing of it can be built: the whole plan is shown in red, so the player sees why.
	TArray<FFieldTrenchPiecePlacement> UnbuildablePlan = FieldTrenchLayout::PlanAlongPath(
		PlanPath, MaximumTrenchLength, Options);
	for (FFieldTrenchPiecePlacement& Piece : UnbuildablePlan)
	{
		Piece.Location.Z = M_StartHeight;
	}
	M_PreviewTrench->SetPlannedPieces(UnbuildablePlan);
	M_PreviewTrench->SetPlanIsValid(false);
}

void UFieldTrenchPlacementComponent::StartPathOnAnchor(
	TArray<FVector2D>& InOutPlanPath,
	FFieldTrenchPlanOptions& InOutOptions,
	const FFieldTrenchAnchorHandle& PlanAnchor,
	const bool bIsJoinedAtEnd) const
{
	const UFieldTrenchAnchorComponent* AnchorComponent = PlanAnchor.Get();
	if (not IsValid(AnchorComponent))
	{
		return;
	}
	InOutOptions.StartPort = AnchorComponent->GetAnchorPort(PlanAnchor.AnchorIndex);
	if (bIsJoinedAtEnd)
	{
		Algo::Reverse(InOutPlanPath);
	}
	const FVector2D AnchorLocation = InOutOptions.StartPort->Location;
	InOutPlanPath[0] = AnchorLocation;
	// The mouse over the anchor's owner, behind the anchor, would turn the trench back into it.
	const FVector2D AnchorOut = FieldTrenchPlacementPrivate::GetYawDirection(InOutOptions.StartPort->Yaw);
	for (int32 PathIndex = InOutPlanPath.Num() - 1; PathIndex >= 1; --PathIndex)
	{
		const FVector2D FromAnchor = InOutPlanPath[PathIndex] - AnchorLocation;
		if (FromAnchor.Size() <= AnchorReleaseRadius && FVector2D::DotProduct(FromAnchor, AnchorOut) < 0.0f)
		{
			InOutPlanPath.RemoveAt(PathIndex);
		}
	}
	// The drag by the anchor is where the player hunted for the snap; followed as drawn, the trench folds back
	// on itself there. It comes out of the anchor in one curve instead and meets the drag further on.
	FieldTrenchLayout::LeadPathOutOfPort(InOutOptions.StartPort.GetValue(), AnchorReleaseRadius, InOutPlanPath);
}

void UFieldTrenchPlacementComponent::ExtendToMinimumShownLength(
	TArray<FVector2D>& InOutPlanPath,
	const FFieldTrenchPlanOptions& Options)
{
	using namespace FieldTrenchPlacementPrivate;
	if (InOutPlanPath.IsEmpty())
	{
		return;
	}
	const FVector2D Start = InOutPlanPath[0];
	float FarthestDistance = 0.0f;
	for (const FVector2D& Point : InOutPlanPath)
	{
		FarthestDistance = FMath::Max(FarthestDistance, FVector2D::Distance(Start, Point));
	}
	if (FarthestDistance >= MinimumShownLength)
	{
		return;
	}
	const FVector2D TowardsMouse = InOutPlanPath.Last() - Start;
	FVector2D Direction = M_ShortTrenchDirection;
	if (TowardsMouse.Size() >= MinimumShortTrenchAimCm)
	{
		Direction = TowardsMouse.GetSafeNormal();
		M_ShortTrenchDirection = Direction;
	}
	else if (Options.StartPort.IsSet())
	{
		// On an anchor the trench leaves the way the anchor points.
		Direction = GetYawDirection(Options.StartPort->Yaw);
	}
	InOutPlanPath = {Start, Start + Direction * MinimumShownLength};
}

FVector2D UFieldTrenchPlacementComponent::GetScreenRightDirection() const
{
	const ACPPController* PlayerController = GetPlayerController();
	if (not IsValid(PlayerController) || not IsValid(PlayerController->PlayerCameraManager))
	{
		return M_ShortTrenchDirection;
	}
	const float CameraYaw = PlayerController->PlayerCameraManager->GetCameraRotation().Yaw;
	return FieldTrenchPlacementPrivate::GetYawDirection(
		CameraYaw + FieldTrenchPlacementPrivate::ScreenRightYawOffsetDegrees);
}

FVector UFieldTrenchPlacementComponent::GetAnchorOrFallbackLocation(
	const FFieldTrenchAnchorHandle& Anchor,
	const FVector& Fallback)
{
	const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
	return IsValid(AnchorComponent) ? AnchorComponent->GetAnchorLocation(Anchor.AnchorIndex) : Fallback;
}

FFieldTrenchAnchorHandle UFieldTrenchPlacementComponent::FindAnchorNear(
	const FVector2D& Location,
	const FFieldTrenchAnchorHandle& CurrentAnchor) const
{
	using namespace FieldTrenchPlacementPrivate;
	if (const UFieldTrenchAnchorComponent* CurrentComponent = CurrentAnchor.Get(); GetIsAnchorFree(CurrentAnchor) &&
		FVector2D::Distance(Location, CurrentComponent->GetAnchorPort(CurrentAnchor.AnchorIndex).Location) <=
		AnchorReleaseRadius)
	{
		return CurrentAnchor;
	}
	const UWorld* World = GetWorld();
	const UFieldTrenchAnchorSubsystem* AnchorSubsystem = IsValid(World)
		? World->GetSubsystem<UFieldTrenchAnchorSubsystem>()
		: nullptr;
	if (not IsValid(AnchorSubsystem))
	{
		return FFieldTrenchAnchorHandle();
	}
	return AnchorSubsystem->FindFreeAnchorNear(Location, AnchorSnapRadius, PlayerOwnedTeam);
}

bool UFieldTrenchPlacementComponent::GetIsAnchorFree(const FFieldTrenchAnchorHandle& Anchor)
{
	const UFieldTrenchAnchorComponent* AnchorComponent = Anchor.Get();
	return IsValid(AnchorComponent) && AnchorComponent->GetIsAnchorFree(Anchor.AnchorIndex);
}

void UFieldTrenchPlacementComponent::UpdateAnchorMarkers(const FVector2D& MouseLocation)
{
	using namespace FieldTrenchPlacementPrivate;
	TArray<FFieldTrenchAnchorMarker> Markers;
	if (GetIsAnchorFree(M_LastPlanAnchor))
	{
		Markers.Add(MakeAnchorMarker(M_LastPlanAnchor, true));
	}
	const bool bIsStartedOnAnchor = GetIsDrawing() && M_StartAnchor.IsSet();
	const UWorld* World = GetWorld();
	const UFieldTrenchAnchorSubsystem* AnchorSubsystem = IsValid(World)
		? World->GetSubsystem<UFieldTrenchAnchorSubsystem>()
		: nullptr;
	if (bIsStartedOnAnchor || not IsValid(AnchorSubsystem))
	{
		ShowAnchorMarkers(Markers);
		return;
	}
	TArray<FFieldTrenchAnchorHandle> FreeAnchors;
	AnchorSubsystem->GetFreeAnchorsOfPlayer(PlayerOwnedTeam, FreeAnchors);
	for (const FFieldTrenchAnchorHandle& Anchor : FreeAnchors)
	{
		const bool bIsNearMouse = FVector2D::Distance(Anchor.Get()->GetAnchorPort(Anchor.AnchorIndex).Location,
		                                              MouseLocation) <= AnchorMarkerShowRadius;
		if (bIsNearMouse && not(Anchor == M_LastPlanAnchor))
		{
			Markers.Add(MakeAnchorMarker(Anchor, false));
		}
	}
	ShowAnchorMarkers(Markers);
}

FFieldTrenchAnchorMarker UFieldTrenchPlacementComponent::MakeAnchorMarker(
	const FFieldTrenchAnchorHandle& Anchor,
	const bool bIsJoined) const
{
	FFieldTrenchAnchorMarker Marker;
	Marker.Location = GetAnchorOrFallbackLocation(Anchor, FVector::ZeroVector) + FVector(0.0f, 0.0f, AnchorMarkerHeight);
	Marker.bIsJoined = bIsJoined;
	return Marker;
}

void UFieldTrenchPlacementComponent::ShowAnchorMarkers(const TArray<FFieldTrenchAnchorMarker>& Markers)
{
	using namespace FieldTrenchPlacementPrivate;
	if (Markers == M_ShownAnchorMarkers)
	{
		return;
	}
	M_ShownAnchorMarkers = Markers;
	for (int32 MarkerIndex = 0; MarkerIndex < Markers.Num(); ++MarkerIndex)
	{
		UStaticMeshComponent* MarkerComponent = GetOrCreateAnchorMarkerComponent(MarkerIndex);
		if (not IsValid(MarkerComponent))
		{
			return;
		}
		const FFieldTrenchAnchorMarker& Marker = Markers[MarkerIndex];
		const float Diameter = Marker.bIsJoined ? JoinedAnchorMarkerDiameter : AnchorMarkerDiameter;
		MarkerComponent->SetWorldLocationAndRotation(Marker.Location, FRotator::ZeroRotator);
		MarkerComponent->SetWorldScale3D(FVector(Diameter / MarkerMeshDiameter));
		MarkerComponent->SetVisibility(true);
	}
	for (int32 MarkerIndex = Markers.Num(); MarkerIndex < M_AnchorMarkerComponents.Num(); ++MarkerIndex)
	{
		if (UStaticMeshComponent* UnusedComponent = M_AnchorMarkerComponents[MarkerIndex]; IsValid(UnusedComponent))
		{
			UnusedComponent->SetVisibility(false);
		}
	}
}

void UFieldTrenchPlacementComponent::HideAnchorMarkers()
{
	ShowAnchorMarkers({});
}

UStaticMeshComponent* UFieldTrenchPlacementComponent::GetOrCreateAnchorMarkerComponent(const int32 MarkerIndex)
{
	if (M_AnchorMarkerComponents.IsValidIndex(MarkerIndex) && IsValid(M_AnchorMarkerComponents[MarkerIndex]))
	{
		return M_AnchorMarkerComponents[MarkerIndex];
	}
	if (not IsValid(AnchorMarkerMesh) || not EnsureAnchorMarkerHost())
	{
		return nullptr;
	}
	UStaticMeshComponent* MarkerComponent = NewObject<UStaticMeshComponent>(M_AnchorMarkerHost);
	MarkerComponent->SetMobility(EComponentMobility::Movable);
	MarkerComponent->SetStaticMesh(AnchorMarkerMesh);
	MarkerComponent->SetMaterial(0, GetAnchorMarkerMaterial());
	// Only seen: nothing traces, overlaps, steers round or is shaded by the sphere.
	MarkerComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MarkerComponent->SetGenerateOverlapEvents(false);
	MarkerComponent->SetCanEverAffectNavigation(false);
	MarkerComponent->SetCastShadow(false);
	MarkerComponent->SetupAttachment(M_AnchorMarkerHost->GetRootComponent());
	MarkerComponent->RegisterComponent();
	if (M_AnchorMarkerComponents.IsValidIndex(MarkerIndex))
	{
		M_AnchorMarkerComponents[MarkerIndex] = MarkerComponent;
	}
	else
	{
		M_AnchorMarkerComponents.Add(MarkerComponent);
	}
	return MarkerComponent;
}

bool UFieldTrenchPlacementComponent::EnsureAnchorMarkerHost()
{
	if (IsValid(M_AnchorMarkerHost))
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParameters.ObjectFlags |= RF_Transient;
	M_AnchorMarkerHost = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParameters);
	if (not IsValid(M_AnchorMarkerHost))
	{
		return false;
	}
	USceneComponent* HostRoot = NewObject<USceneComponent>(M_AnchorMarkerHost);
	HostRoot->SetMobility(EComponentMobility::Movable);
	M_AnchorMarkerHost->SetRootComponent(HostRoot);
	HostRoot->RegisterComponent();
	return true;
}

UMaterialInterface* UFieldTrenchPlacementComponent::GetAnchorMarkerMaterial()
{
	using namespace FieldTrenchPlacementPrivate;
	if (IsValid(M_AnchorMarkerMaterial))
	{
		return M_AnchorMarkerMaterial;
	}
	UMaterialInterface* BaseMaterial = AnchorMarkerMaterial.LoadSynchronous();
	if (not IsValid(BaseMaterial))
	{
		return nullptr;
	}
	M_AnchorMarkerMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	M_AnchorMarkerMaterial->SetScalarParameterValue(PlacementOkayParameter, 1.0f);
	return M_AnchorMarkerMaterial;
}

#if RTS_WITH_MAP_TESTS
int32 UFieldTrenchPlacementComponent::MapTest_GetVisibleAnchorMarkerCount() const
{
	int32 VisibleCount = 0;
	for (const UStaticMeshComponent* MarkerComponent : M_AnchorMarkerComponents)
	{
		if (IsValid(MarkerComponent) && MarkerComponent->IsVisible())
		{
			++VisibleCount;
		}
	}
	return VisibleCount;
}
#endif

TArray<FFieldTrenchPiecePlacement> UFieldTrenchPlacementComponent::PlanBuildableTrench(
	const TArray<FVector2D>& DragPath,
	const FFieldTrenchPlanOptions& Options)
{
	using namespace FieldTrenchPlacementPrivate;
	float MaximumLength = MaximumTrenchLength;
	// Without a start cap the first piece is already trench worth keeping.
	const int32 PiecesBeforeTrench = Options.GetHasStartCap() ? 1 : 0;
	TArray<FFieldTrenchPiecePlacement> Pieces;
	for (int32 Attempt = 0; Attempt < MaximumShortenAttempts; ++Attempt)
	{
		Pieces = M_PreviewTrench->PlanOnGround(DragPath, MaximumLength, M_StartHeight, Options);
		if (Pieces.IsEmpty() || GetArePiecesBuildable(Pieces))
		{
			return Pieces;
		}
		// The trench is laid in the same order again, but ends before the first piece that does not fit.
		const int32 FirstBadPiece = M_PreviewTrench->GetPieces().IndexOfByPredicate(
			[this](const FFieldTrenchPieceRuntime& Piece)
			{
				return Piece.SlopeDegrees > MaximumSlope ||
					(GetHasRadiiConstraint() && not GetIsWithinBuildRadii(Piece.GroundTransform.GetLocation()));
			});
		if (FirstBadPiece <= PiecesBeforeTrench)
		{
			Pieces.Reset();
			return Pieces;
		}
		float KeptLength = 0.0f;
		for (int32 PieceIndex = 0; PieceIndex < FirstBadPiece; ++PieceIndex)
		{
			KeptLength += Pieces[PieceIndex].LengthCm;
		}
		const float EndCapLength = FieldTrenchLayout::GetPieceDefinition(EFieldTrenchPiece::End).LengthCm;
		const float ShortenedLength = KeptLength + EndCapLength + LengthTolerance;
		if (ShortenedLength < MaximumLength - LengthTolerance)
		{
			MaximumLength = ShortenedLength;
			continue;
		}
		// No progress: the end cap of the shortened plan sits where the bad piece started, on the same bad ground
		// (past the build radius edge or on a slope), so the same plan came back. Without this every drag across the
		// radius edge planned nothing at all after the last try. The last kept piece goes too, so the cap lands on
		// ground the plan already found good.
		const int32 LastKeptPiece = FirstBadPiece - 1;
		if (LastKeptPiece <= PiecesBeforeTrench)
		{
			Pieces.Reset();
			return Pieces;
		}
		MaximumLength = KeptLength - Pieces[LastKeptPiece].LengthCm + EndCapLength + LengthTolerance;
	}
	Pieces.Reset();
	return Pieces;
}

bool UFieldTrenchPlacementComponent::GetArePiecesBuildable(const TArray<FFieldTrenchPiecePlacement>& Pieces)
{
	// The preview lays the pieces onto the ground, which tells how far each has to lean.
	M_PreviewTrench->SetPlannedPieces(Pieces);
	for (const FFieldTrenchPieceRuntime& Piece : M_PreviewTrench->GetPieces())
	{
		const bool bIsOutsideRadii = GetHasRadiiConstraint() &&
			not GetIsWithinBuildRadii(Piece.GroundTransform.GetLocation());
		if (Piece.SlopeDegrees > MaximumSlope || bIsOutsideRadii)
		{
			return false;
		}
	}
	return true;
}

void UFieldTrenchPlacementComponent::ResetPlacement()
{
	M_Trainer.Reset();
	M_BuildRadii.Reset();
	M_CostPerPiece.Reset();
	M_DragPath.Reset();
	M_LastPlanPath.Reset();
	M_PlannedPieces.Reset();
	M_StartAnchor.Reset();
	M_EndAnchor.Reset();
	M_LastPlanAnchor.Reset();
	const bool bWasPlacing = M_Phase != EFieldTrenchPlacementPhase::Idle;
	M_Phase = EFieldTrenchPlacementPhase::Idle;
	SetComponentTickEnabled(false);
	HideAnchorMarkers();
	// Only the trench's own panel: an idle reset must not hide the panel of a building preview that is showing.
	if (bWasPlacing)
	{
		HidePlacementPanel();
	}
}

UW_PlacementPanel* UFieldTrenchPlacementComponent::GetPlacementPanel() const
{
	const ACPPController* PlayerController = GetPlayerController();
	const ACPPConstructionPreview* ConstructionPreview = IsValid(PlayerController)
		? PlayerController->CPPConstructionPreviewRef
		: nullptr;
	return IsValid(ConstructionPreview) ? ConstructionPreview->GetPlacementPanel() : nullptr;
}

void UFieldTrenchPlacementComponent::UpdatePlacementPanel(const float DeltaTime) const
{
	UW_PlacementPanel* PlacementPanel = GetPlacementPanel();
	if (not IsValid(PlacementPanel) || not GetIsPlacing())
	{
		return;
	}
	PlacementPanel->ShowPanel();
	PlacementPanel->SetContent(MakePlacementPanelContent());
	// The whole drawn trench, so the panel docks beside it and never over the line being laid.
	PlacementPanel->UpdateDocking(IsValid(M_PreviewTrench)
		                              ? M_PreviewTrench->GetComponentsBoundingBox(/*bNonColliding=*/ true)
		                              : FBox(ForceInit), DeltaTime);
}

FPlacementPanelContent UFieldTrenchPlacementComponent::MakePlacementPanelContent() const
{
	constexpr float CentimetresPerMetre = 100.f;
	const bool bIsDrawing = M_Phase == EFieldTrenchPlacementPhase::Drawing;
	const bool bCanBuildPlan = not M_PlannedPieces.IsEmpty();
	const bool bIsJoinedToAnchor = M_LastPlanAnchor.IsSet();
	FPlacementPanelContent Content;
	Content.Title = NSLOCTEXT("PlacementPanel", "TrenchTitle", "DIG FIELD TRENCH");
	if (not bCanBuildPlan)
	{
		Content.Status = EPlacementPanelStatus::Blocked;
		Content.StatusText = NSLOCTEXT("PlacementPanel", "TrenchBlocked", "Can't dig here: too steep or outside the build radius");
	}
	else if (bIsDrawing)
	{
		Content.Status = EPlacementPanelStatus::Ready;
		Content.StatusText = bIsJoinedToAnchor
			                     ? NSLOCTEXT("PlacementPanel", "TrenchFinishJoined", "Click to finish, joined to the trench port")
			                     : NSLOCTEXT("PlacementPanel", "TrenchFinish", "Click to finish the trench");
	}
	else
	{
		Content.Status = EPlacementPanelStatus::Info;
		Content.StatusText = bIsJoinedToAnchor
			                     ? NSLOCTEXT("PlacementPanel", "TrenchStartJoined", "Click to start at the trench port")
			                     : NSLOCTEXT("PlacementPanel", "TrenchStart", "Click to set the start");
	}
	const float LengthCm = GetPlannedLengthCm();
	Content.Stats.Add({NSLOCTEXT("PlacementPanel", "TrenchLengthLabel", "Length"),
		FText::FromString(FString::Printf(TEXT("%.1f / %.0f m"), LengthCm / CentimetresPerMetre,
		                                  MaximumTrenchLength / CentimetresPerMetre)), false});
	if (not M_CostPerPiece.IsEmpty())
	{
		Content.Stats.Add({NSLOCTEXT("PlacementPanel", "TrenchCostLabel", "Cost while dug"), MakeCostText(),
			false});
	}
	Content.Stats.Add({NSLOCTEXT("PlacementPanel", "TrenchJoinLabel", "Trench port"),
		bIsJoinedToAnchor
			? NSLOCTEXT("PlacementPanel", "TrenchJoined", "Joined")
			: NSLOCTEXT("PlacementPanel", "TrenchNotJoined", "Move near a pit's port or a trench end"), false});
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "PrimaryKey", "LMB")},
		bIsDrawing
			? NSLOCTEXT("PlacementPanel", "TrenchFinishAction", "Finish")
			: NSLOCTEXT("PlacementPanel", "TrenchStartAction", "Set start")});
	Content.KeyHints.Add({{NSLOCTEXT("PlacementPanel", "SecondaryKey", "RMB")},
		NSLOCTEXT("PlacementPanel", "CancelAction", "Cancel")});
	return Content;
}

float UFieldTrenchPlacementComponent::GetPlannedLengthCm() const
{
	float LengthCm = 0.0f;
	for (const FFieldTrenchPiecePlacement& Piece : M_PlannedPieces)
	{
		LengthCm += Piece.LengthCm;
	}
	return LengthCm;
}

FText UFieldTrenchPlacementComponent::MakeCostText() const
{
	// Every piece, whatever its length, pays the same price when its digging starts.
	TArray<FString> CostParts;
	for (const TPair<ERTSResourceType, int32>& Cost : M_CostPerPiece)
	{
		CostParts.Add(FString::Printf(TEXT("%d %s"), Cost.Value * M_PlannedPieces.Num(),
		                              *Global_GetResourceTypeDisplayString(Cost.Key)));
	}
	return FText::FromString(FString::Join(CostParts, TEXT(", ")));
}

void UFieldTrenchPlacementComponent::HidePlacementPanel() const
{
	if (UW_PlacementPanel* PlacementPanel = GetPlacementPanel())
	{
		PlacementPanel->HidePanel();
	}
}
