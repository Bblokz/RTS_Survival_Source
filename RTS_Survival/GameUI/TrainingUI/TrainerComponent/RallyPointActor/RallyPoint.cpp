// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RallyPoint.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconDataAsset.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconTypes.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconWidgetPoolManager.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconWorldSubsystem.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/RTSVerticalAnimatedIcon.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "UObject/ConstructorHelpers.h"

namespace RallyLineConstants
{
	// Engine plane is 100 x 100 cm; instance scale is the dash size divided by this.
	constexpr float PlaneMeshSize = 100.f;
	constexpr float TraceHalfHeight = 1500.f;
	// The icon's bottom-centre sits on the anchor point above the marker.
	const FVector2D ActionIconPivot(0.5, 1.0);
}

ARTSRallyPointActor::ARTSRallyPointActor()
{
	PrimaryActorTick.bCanEverTick = false;

	M_SimpleRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_SimpleRoot);

	M_LineDashes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LineDashes"));
	M_LineDashes->SetupAttachment(M_SimpleRoot);
	M_LineDashes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_LineDashes->SetCanEverAffectNavigation(false);
	M_LineDashes->SetCastShadow(false);
	M_LineDashes->SetReceivesDecals(false);
	M_LineDashes->SetGenerateOverlapEvents(false);
	M_LineDashes->bSelectable = false;

	M_ActionIcon = CreateDefaultSubobject<UWidgetComponent>(TEXT("ActionIcon"));
	M_ActionIcon->SetupAttachment(M_SimpleRoot);
	M_ActionIcon->SetWidgetSpace(EWidgetSpace::Screen);
	M_ActionIcon->SetDrawAtDesiredSize(true);
	M_ActionIcon->SetPivot(RallyLineConstants::ActionIconPivot);
	M_ActionIcon->SetWidgetClass(UW_RTSVerticalAnimatedIcon::StaticClass());
	M_ActionIcon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_ActionIcon->SetGenerateOverlapEvents(false);
	M_ActionIcon->SetCanEverAffectNavigation(false);
	M_ActionIcon->SetVisibility(false);
	M_ActionIcon->SetHiddenInGame(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneMesh.Succeeded())
	{
		DashMesh = PlaneMesh.Object;
	}

	// This actor is only a marker; keep collisions off by default.
	SetActorEnableCollision(false);
}

void ARTSRallyPointActor::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitActionIcon();
	// Visibility is controlled by the owning TrainerComponent; hiding the actor also hides the line.
	if (not GetIsValidLineDashes())
	{
		return;
	}
	M_LineDashes->SetStaticMesh(DashMesh);
	if (DashMaterial)
	{
		M_LineDashes->SetMaterial(0, DashMaterial);
	}
	else
	{
		RTSFunctionLibrary::ReportError("Rally point " + GetName() + " has no DashMaterial; the rally line is not drawn.");
	}
}

void ARTSRallyPointActor::UpdateLineFrom(const FVector& LineStart)
{
	if (not GetIsValidLineDashes())
	{
		return;
	}
	M_LineDashes->ClearInstances();
	if (not DashMesh || not DashMaterial)
	{
		return;
	}

	const FVector LineEnd = GetActorLocation();
	FVector Direction = LineEnd - LineStart;
	Direction.Z = 0.f;
	const float FlatLength = Direction.Size();
	const float DrawLength = FlatLength - StartClearance - EndClearance;
	if (DrawLength < DashLength)
	{
		return;
	}
	Direction /= FlatLength;

	const float Step = DashLength + DashGap;
	const int32 DashCount = FMath::Min(MaxDashes, FMath::FloorToInt((DrawLength + DashGap) / Step));
	// Anchor the run at the marker end so the last dash always stops at the same distance from the ring.
	const float FirstDashOffset = StartClearance + DrawLength - (DashCount * Step - DashGap);

	TArray<FTransform> DashTransforms;
	DashTransforms.Reserve(DashCount);
	for (int32 DashIndex = 0; DashIndex < DashCount; ++DashIndex)
	{
		const float DashStartDistance = FirstDashOffset + DashIndex * Step;
		const float DashEndDistance = DashStartDistance + DashLength;
		const float FallbackStartZ = FMath::Lerp(LineStart.Z, LineEnd.Z, DashStartDistance / FlatLength);
		const float FallbackEndZ = FMath::Lerp(LineStart.Z, LineEnd.Z, DashEndDistance / FlatLength);
		const FVector DashStart = GetGroundPoint(LineStart + Direction * DashStartDistance, FallbackStartZ);
		const FVector DashEnd = GetGroundPoint(LineStart + Direction * DashEndDistance, FallbackEndZ);

		// Tilt each dash along the slope so it does not dip into or float above the ground.
		const FVector Along = DashEnd - DashStart;
		const FVector Scale(Along.Size() / RallyLineConstants::PlaneMeshSize,
		                    DashWidth / RallyLineConstants::PlaneMeshSize, 1.f);
		DashTransforms.Emplace(Along.Rotation(), (DashStart + DashEnd) * 0.5f, Scale);
	}
	constexpr bool bShouldReturnIndices = false;
	constexpr bool bWorldSpace = true;
	M_LineDashes->AddInstances(DashTransforms, bShouldReturnIndices, bWorldSpace);
}

void ARTSRallyPointActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearRallyTarget();
	M_ActionIconSlate.Reset();
	Super::EndPlay(EndPlayReason);
}

void ARTSRallyPointActor::SetRallyTarget(const ERallyPointAction Action, AActor* Target)
{
	ClearRallyTarget();
	if (not FRallyPointActionHelpers::GetIsTargetUsable(Action, Target))
	{
		return;
	}
	M_RallyAction = Action;
	M_RallyTarget = Target;
	Target->OnDestroyed.AddUniqueDynamic(this, &ARTSRallyPointActor::OnRallyTargetDestroyed);
	UpdateActionIcon();
}

void ARTSRallyPointActor::ClearRallyTarget()
{
	if (AActor* OldTarget = M_RallyTarget.Get())
	{
		OldTarget->OnDestroyed.RemoveDynamic(this, &ARTSRallyPointActor::OnRallyTargetDestroyed);
	}
	M_RallyTarget.Reset();
	M_RallyAction = ERallyPointAction::None;
	HideActionIcon();
}

void ARTSRallyPointActor::RefreshRallyTarget()
{
	if (M_RallyAction == ERallyPointAction::None)
	{
		return;
	}
	if (not FRallyPointActionHelpers::GetIsTargetUsable(M_RallyAction, M_RallyTarget.Get()))
	{
		ClearRallyTarget();
	}
}

FVector ARTSRallyPointActor::GetGroundLocationUnder(const FVector& Location) const
{
	return GetGroundPoint(Location, Location.Z) - FVector(0.f, 0.f, HeightAboveGround);
}

void ARTSRallyPointActor::SetActorHiddenInGame(const bool bNewHidden)
{
	Super::SetActorHiddenInGame(bNewHidden);
	UpdateActionIcon();
}

void ARTSRallyPointActor::OnRallyTargetDestroyed(AActor* DestroyedActor)
{
	ClearRallyTarget();
}

void ARTSRallyPointActor::BeginPlay_InitActionIcon()
{
	if (not GetIsValidActionIcon())
	{
		return;
	}
	M_ActionIcon->SetRelativeLocation(FVector(0.f, 0.f, ActionIconHeight));
	M_ActionIcon->InitWidget();
	M_ActionIconWidget = Cast<UW_RTSVerticalAnimatedIcon>(M_ActionIcon->GetUserWidgetObject());
	if (not IsValid(M_ActionIconWidget))
	{
		// No local player (dedicated or headless worlds): the rally point works without its icon.
		return;
	}
	M_ActionIconSlate = M_ActionIconWidget->TakeWidget();
	M_ActionIconWidget->SetDormant();
}

void ARTSRallyPointActor::UpdateActionIcon()
{
	if (IsHidden() || M_RallyAction == ERallyPointAction::None || not IsValid(M_ActionIconWidget)
		|| not GetIsValidActionIcon())
	{
		HideActionIcon();
		return;
	}
	const UWorld* World = GetWorld();
	const UAnimatedIconWorldSubsystem* IconSubsystem = World ? World->GetSubsystem<UAnimatedIconWorldSubsystem>() : nullptr;
	const UAnimatedIconWidgetPoolManager* IconCatalog = IconSubsystem
		                                                    ? IconSubsystem->GetAnimatedIconWidgetPoolManager()
		                                                    : nullptr;
	FRTSVerticalAnimatedIconDefinition IconDefinition;
	if (not IsValid(IconCatalog) || not IconCatalog->TryGetCatalogIconDefinition(
		FRallyPointActionHelpers::GetIconForAction(M_RallyAction, M_RallyTarget.Get()), IconDefinition))
	{
		// No artwork for this action: the rally point still works, only without its icon.
		HideActionIcon();
		return;
	}
	IconDefinition.DisplaySize *= ActionIconScale;
	if (not M_ActionIconWidget->ActivateIcon(IconDefinition, IconDefinition.Texture.Get()))
	{
		HideActionIcon();
		return;
	}
	M_ActionIcon->SetHiddenInGame(false);
	M_ActionIcon->SetVisibility(true);
}

void ARTSRallyPointActor::HideActionIcon()
{
	if (IsValid(M_ActionIcon))
	{
		M_ActionIcon->SetVisibility(false);
		M_ActionIcon->SetHiddenInGame(true);
	}
	if (IsValid(M_ActionIconWidget))
	{
		M_ActionIconWidget->SetDormant();
	}
}

bool ARTSRallyPointActor::GetIsValidActionIcon() const
{
	if (IsValid(M_ActionIcon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("ActionIcon component invalid on rally point " + GetName());
	return false;
}

bool ARTSRallyPointActor::GetIsValidLineDashes() const
{
	if (IsValid(M_LineDashes))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("LineDashes component invalid on rally point " + GetName());
	return false;
}

FVector ARTSRallyPointActor::GetGroundPoint(const FVector& Location, const float FallbackZ) const
{
	FVector GroundPoint(Location.X, Location.Y, FallbackZ);
	UWorld* World = GetWorld();
	if (not World)
	{
		return GroundPoint + FVector(0.f, 0.f, HeightAboveGround);
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RallyLineGround), false, this);
	// The trainer's own building would lift the first dashes onto its roof.
	QueryParams.AddIgnoredActor(GetOwner());
	const FVector TraceStart(Location.X, Location.Y, FallbackZ + RallyLineConstants::TraceHalfHeight);
	const FVector TraceEnd(Location.X, Location.Y, FallbackZ - RallyLineConstants::TraceHalfHeight);
	FHitResult GroundHit;
	if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE, QueryParams))
	{
		GroundPoint.Z = GroundHit.ImpactPoint.Z;
	}
	return GroundPoint + FVector(0.f, 0.f, HeightAboveGround);
}
