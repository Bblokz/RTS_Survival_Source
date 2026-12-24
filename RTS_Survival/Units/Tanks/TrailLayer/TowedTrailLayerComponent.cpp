// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/TrailLayer/TowedTrailLayerComponent.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace TowedTrailLayerConstants
{
	constexpr float GroundTraceHalfHeightCm = 400.f;
	constexpr float NearlyDeployedAlpha = 0.99f;
}

UTowedTrailLayerComponent::UTowedTrailLayerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTowedTrailLayerComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<ATankMaster>(GetOwner());
	if (not GetIsValidTank())
	{
		return;
	}
	BeginPlay_FindRigParts();
	PoseRig(0.f);
}

bool UTowedTrailLayerComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Tank", "GetIsValidTank", GetOwner());
	return false;
}

void UTowedTrailLayerComponent::BeginPlay_FindRigParts()
{
	TInlineComponentArray<USceneComponent*> SceneComponents(M_Tank.Get());
	for (FTrailRigPart& RigPart : RigParts)
	{
		USceneComponent* const* FoundComponent = SceneComponents.FindByPredicate(
			[&RigPart](const USceneComponent* SceneComponent)
			{
				return IsValid(SceneComponent) && SceneComponent->GetFName() == RigPart.ComponentName;
			});
		if (FoundComponent == nullptr)
		{
			RTSFunctionLibrary::ReportError(FString::Printf(
				TEXT("Trail layer on %s has no component named %s"), *GetNameSafe(GetOwner()),
				*RigPart.ComponentName.ToString()));
			continue;
		}
		RigPart.M_Component = *FoundComponent;
	}
}

void UTowedTrailLayerComponent::StartLaying()
{
	if (not GetIsValidTank())
	{
		return;
	}
	bM_IsLaying = true;
	M_DropsMade = 0;
	// The first item falls as soon as the rig is down and the vehicle rolls.
	M_DistanceSinceDropCm = DropSpacingCm;
	M_LastLocation = M_Tank->GetActorLocation();
	SetComponentTickEnabled(true);
	OnLayingStarted();
}

void UTowedTrailLayerComponent::StopLaying()
{
	if (not bM_IsLaying)
	{
		return;
	}
	// The tick goes on until the rig is folded.
	bM_IsLaying = false;
	OnLayingStopped();
}

void UTowedTrailLayerComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                              FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not M_Tank.IsValid())
	{
		SetComponentTickEnabled(false);
		return;
	}
	const float ForwardDistanceCm = ConsumeForwardDistance();
	UpdateDeployAlpha(DeltaTime);
	PoseRig(ForwardDistanceCm);
	if (bM_IsLaying)
	{
		LayAlongDistance(ForwardDistanceCm);
		return;
	}
	if (M_DeployAlpha <= 0.f)
	{
		SetComponentTickEnabled(false);
	}
}

void UTowedTrailLayerComponent::UpdateDeployAlpha(const float DeltaTime)
{
	const float TargetAlpha = bM_IsLaying ? 1.f : 0.f;
	M_DeployAlpha = FMath::FInterpConstantTo(M_DeployAlpha, TargetAlpha, DeltaTime,
	                                         1.f / FMath::Max(DeploySeconds, UE_KINDA_SMALL_NUMBER));
}

float UTowedTrailLayerComponent::GetMaxPlausibleStepCm() const
{
	// A longer step is a teleport (recovery, cinematic), not driving: it must not empty the load at once.
	return DropSpacingCm;
}

float UTowedTrailLayerComponent::ConsumeForwardDistance()
{
	const FVector CurrentLocation = M_Tank->GetActorLocation();
	const FVector Step = CurrentLocation - M_LastLocation;
	M_LastLocation = CurrentLocation;
	const float ForwardDistanceCm = FVector::DotProduct(Step, M_Tank->GetActorForwardVector());
	return ForwardDistanceCm > 0.f && ForwardDistanceCm < GetMaxPlausibleStepCm() ? ForwardDistanceCm : 0.f;
}

void UTowedTrailLayerComponent::PoseRig(const float ForwardDistanceCm)
{
	const float SmoothAlpha = FMath::SmoothStep(0.f, 1.f, M_DeployAlpha);
	for (const FTrailRigPart& RigPart : RigParts)
	{
		USceneComponent* PartComponent = RigPart.M_Component.Get();
		if (not IsValid(PartComponent))
		{
			continue;
		}
		if (RigPart.RollRadiusCm > 0.f)
		{
			const float RollDegrees = M_DeployAlpha >= TowedTrailLayerConstants::NearlyDeployedAlpha
				                          ? FMath::RadiansToDegrees(ForwardDistanceCm / RigPart.RollRadiusCm)
				                          : 0.f;
			PartComponent->AddLocalRotation(FRotator(-RollDegrees, 0.f, 0.f));
			continue;
		}
		PartComponent->SetRelativeRotation(FQuat::Slerp(
			RigPart.StowedRotation.Quaternion(), RigPart.DeployedRotation.Quaternion(), SmoothAlpha));
	}
}

void UTowedTrailLayerComponent::LayAlongDistance(const float ForwardDistanceCm)
{
	const bool bIsRigDown = M_DeployAlpha >= TowedTrailLayerConstants::NearlyDeployedAlpha;
	if (not bIsRigDown || ForwardDistanceCm <= 0.f || GetIsLoadUsedUp() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_DistanceSinceDropCm += ForwardDistanceCm;
	if (M_DistanceSinceDropCm < DropSpacingCm)
	{
		return;
	}
	const URTSComponent* TankRTSComponent = M_Tank->GetRTSComponent();
	FTransform GroundTransform;
	if (not IsValid(TankRTSComponent) || not TryGetDropTransform(GroundTransform))
	{
		return;
	}
	M_DistanceSinceDropCm = 0.f;
	if (DropAt(GroundTransform, TankRTSComponent->GetOwningPlayer()))
	{
		++M_DropsMade;
	}
}

bool UTowedTrailLayerComponent::TryGetDropTransform(FTransform& OutGroundTransform) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector DropLocation = M_Tank->GetActorLocation()
		- M_Tank->GetActorForwardVector() * DropDistanceBehindCm;
	const FVector HalfTrace(0.f, 0.f, TowedTrailLayerConstants::GroundTraceHalfHeightCm);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TowedTrailLayerDrop), false, M_Tank.Get());
	FHitResult GroundHit;
	if (not World->LineTraceSingleByChannel(GroundHit, DropLocation + HalfTrace, DropLocation - HalfTrace,
	                                        COLLISION_TRACE_LANDSCAPE, QueryParams))
	{
		return false;
	}
	OutGroundTransform = FTransform(FRotator(0.f, M_Tank->GetActorRotation().Yaw, 0.f), GroundHit.ImpactPoint);
	return true;
}

bool UTowedTrailLayerComponent::DropAt(const FTransform& /*GroundTransform*/, const uint8 /*OwningPlayer*/)
{
	return false;
}
