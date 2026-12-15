// Copyright (C) Bas Blokzijl - All rights reserved.

#include "AircraftVtolEnginesComponent.h"

#include "AnimationRuntime.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftState/AircraftState.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

const FName UAircraftVtolEnginesComponent::EnginesComponentTag(TEXT("VtolEngines"));

namespace AircraftVtolEnginesPrivate
{
	// Changes smaller than this are not written to the component, so a parked aircraft costs no transform updates.
	constexpr float PitchWriteTolerance = 0.01f;
	constexpr int32 RotorPhaseIndex = 0;
	constexpr float CruiseTurnsPerSecond = 0.82f;
	constexpr float LiftTurnsPerSecond = 1.18f;
	constexpr float SpoolAcceleration = 1.6f;
	const FName ExhaustTag(TEXT("VtolExhaust"));
	constexpr float MinDeltaTime = 1.e-4f;
}

UAircraftVtolEnginesComponent::UAircraftVtolEnginesComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UAircraftVtolEnginesComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Aircraft = Cast<AAircraftMaster>(GetOwner());
	if (not GetIsValidAircraft())
	{
		SetComponentTickEnabled(false);
		return;
	}
	BeginPlay_CreateEnginesComponent();
	if (not IsValid(M_EnginesComponent))
	{
		SetComponentTickEnabled(false);
		return;
	}
	// Landed or flying is only known once the aircraft has moved a frame; until then the engines hold their pose.
	M_CurrentPitch = M_Aircraft->GetLandedState() == EAircraftLandingState::Landed ? Tilt.LandedPitch : 0.f;
	ApplyPitch(M_CurrentPitch);
}

void UAircraftVtolEnginesComponent::BeginPlay_CreateEnginesComponent()
{
	USkeletalMeshComponent* AircraftMesh = M_Aircraft->FindComponentByClass<USkeletalMeshComponent>();
	if (not IsValid(Mount.EnginesMesh) || not IsValid(AircraftMesh))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("UAircraftVtolEnginesComponent on %s: no engines mesh set or the aircraft has no skeletal mesh."),
			*GetOwner()->GetName()));
		return;
	}
	USceneComponent* AttachParent = FindAttachParent(*AircraftMesh);
	const FName ComponentName = MakeUniqueObjectName(GetOwner(), UStaticMeshComponent::StaticClass(),
	                                                 EnginesComponentTag);
	UStaticMeshComponent* Engines = NewObject<UStaticMeshComponent>(GetOwner(), ComponentName);
	Engines->SetStaticMesh(Mount.EnginesMesh);
	Engines->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Engines->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Engines->SetCanEverAffectNavigation(false);
	Engines->SetGenerateOverlapEvents(false);
	Engines->ComponentTags.Add(EnginesComponentTag);
	FName SocketName = NAME_None;
	const FTransform RelativeTransform = GetPivotRelativeTransform(*AttachParent, SocketName);
	Engines->SetupAttachment(AttachParent, SocketName);
	Engines->SetRelativeTransform(RelativeTransform);
	Engines->RegisterComponent();
	GetOwner()->AddInstanceComponent(Engines);
	M_EnginesComponent = Engines;
	M_BaseRelativeRotation = RelativeTransform.GetRotation();
	if (IsValid(Mount.ExhaustSystem) && GetNetMode() != NM_DedicatedServer)
	{
		CreateExhaust(*Engines, Mount.Nozzle);
		CreateExhaust(*Engines, FVector(Mount.Nozzle.X, -Mount.Nozzle.Y, Mount.Nozzle.Z));
	}
}

void UAircraftVtolEnginesComponent::CreateExhaust(UStaticMeshComponent& Engines, FVector Nozzle) const
{
	UNiagaraComponent* Jet = NewObject<UNiagaraComponent>(GetOwner());
	Jet->SetAutoActivate(false);
	Jet->SetAsset(Mount.ExhaustSystem);
	Jet->ComponentTags.Add(AircraftVtolEnginesPrivate::ExhaustTag);
	Jet->SetupAttachment(&Engines);
	// The emitter cone points along local Z. Exhaust leaves the nacelle along -X.
	Jet->SetRelativeLocationAndRotation(Nozzle, FRotationMatrix::MakeFromZ(-FVector::ForwardVector).Rotator());
	Jet->RegisterComponent();
	GetOwner()->AddInstanceComponent(Jet);
}

void UAircraftVtolEnginesComponent::UpdateBoosters(const float DeltaTime)
{
	using namespace AircraftVtolEnginesPrivate;
	if (not GetIsValidAircraft() || not GetIsValidEnginesComponent() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const EAircraftLandingState State = M_Aircraft->GetLandedState();
	const bool bPowered = State != EAircraftLandingState::Landed && State != EAircraftLandingState::None;
	if (bPowered != bM_ExhaustActive)
	{
		bM_ExhaustActive = bPowered;
		for (USceneComponent* Child : M_EnginesComponent->GetAttachChildren())
		{
			if (IsValid(Child) && Child->ComponentHasTag(ExhaustTag))
			{
				Child->SetActive(bPowered, bPowered);
			}
		}
	}
	if (not bPowered && M_RotorSpeed == 0.f)
	{
		return;
	}
	const float Lift = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(M_CurrentPitch)));
	const float Speed = bPowered ? FMath::Lerp(CruiseTurnsPerSecond, LiftTurnsPerSecond, Lift) : 0.f;
	M_RotorSpeed = FMath::FInterpConstantTo(M_RotorSpeed, Speed, DeltaTime, SpoolAcceleration);
	M_RotorPhase = FMath::Frac(M_RotorPhase + M_RotorSpeed * DeltaTime);
	M_EnginesComponent->SetCustomPrimitiveDataFloat(RotorPhaseIndex, M_RotorPhase);
}

FTransform UAircraftVtolEnginesComponent::GetPivotRelativeTransform(const USceneComponent& AttachParent,
                                                                    FName& OutSocketName) const
{
	const FTransform PivotTransform(Mount.PivotLocation);
	OutSocketName = NAME_None;
	if (Mount.AttachBoneName.IsNone())
	{
		return PivotTransform;
	}
	const USkinnedMeshComponent* SkinnedParent = Cast<USkinnedMeshComponent>(&AttachParent);
	const USkinnedAsset* SkinnedAsset = IsValid(SkinnedParent) ? SkinnedParent->GetSkinnedAsset() : nullptr;
	const int32 BoneIndex = IsValid(SkinnedAsset)
		                        ? SkinnedAsset->GetRefSkeleton().FindBoneIndex(Mount.AttachBoneName)
		                        : INDEX_NONE;
	if (BoneIndex == INDEX_NONE)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("UAircraftVtolEnginesComponent on %s: bone %s not found on %s; the engines hang on the component."),
			*GetOwner()->GetName(), *Mount.AttachBoneName.ToString(), *AttachParent.GetName()));
		return PivotTransform;
	}
	OutSocketName = Mount.AttachBoneName;
	const FTransform BoneReferenceTransform = FAnimationRuntime::GetComponentSpaceTransformRefPose(
		SkinnedAsset->GetRefSkeleton(), BoneIndex);
	return PivotTransform.GetRelativeTransform(BoneReferenceTransform);
}

USceneComponent* UAircraftVtolEnginesComponent::FindAttachParent(USceneComponent& AircraftMesh) const
{
	if (Mount.AttachComponentName.IsNone())
	{
		return &AircraftMesh;
	}
	TArray<USceneComponent*> SceneComponents;
	GetOwner()->GetComponents<USceneComponent>(SceneComponents);
	for (USceneComponent* SceneComponent : SceneComponents)
	{
		if (IsValid(SceneComponent) && SceneComponent->GetFName() == Mount.AttachComponentName)
		{
			return SceneComponent;
		}
	}
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("UAircraftVtolEnginesComponent on %s: attach component %s not found; the engines follow the skeletal mesh."),
		*GetOwner()->GetName(), *Mount.AttachComponentName.ToString()));
	return &AircraftMesh;
}

void UAircraftVtolEnginesComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                                  FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsValidAircraft() || not GetIsValidEnginesComponent())
	{
		SetComponentTickEnabled(false);
		return;
	}
	UpdateBoosters(DeltaTime);
	const bool bHadGroundSpeed = bM_HasLastLocation;
	const float GroundSpeed = MeasureGroundSpeed(DeltaTime);
	if (not bHadGroundSpeed)
	{
		return;
	}
	const float TargetPitch = GetTargetTiltAlpha(GroundSpeed) * Tilt.LandedPitch;
	// A plane spawned in flight starts with flat engines and a parked one with lowered engines: no swing at spawn.
	const float NewPitch = bM_HasSnappedToTarget
		                       ? FMath::FInterpConstantTo(M_CurrentPitch, TargetPitch, DeltaTime,
		                                                  Tilt.TiltDegreesPerSecond)
		                       : TargetPitch;
	bM_HasSnappedToTarget = true;
	if (FMath::Abs(NewPitch - M_CurrentPitch) < AircraftVtolEnginesPrivate::PitchWriteTolerance)
	{
		return;
	}
	M_CurrentPitch = NewPitch;
	ApplyPitch(M_CurrentPitch);
}

float UAircraftVtolEnginesComponent::GetTargetTiltAlpha(const float GroundSpeed) const
{
	if (M_Aircraft->GetLandedState() != EAircraftLandingState::Airborne)
	{
		// Parked, waiting for a bay, or on the vertical part of a take-off or landing.
		return 1.f;
	}
	const float CruiseSpeed = FMath::Max(Tilt.CruiseSpeed, Tilt.HoverSpeed + 1.f);
	return 1.f - FMath::SmoothStep(Tilt.HoverSpeed, CruiseSpeed, GroundSpeed);
}

float UAircraftVtolEnginesComponent::MeasureGroundSpeed(const float DeltaTime)
{
	const FVector Location = GetOwner()->GetActorLocation();
	float GroundSpeed = 0.f;
	if (bM_HasLastLocation && DeltaTime > AircraftVtolEnginesPrivate::MinDeltaTime)
	{
		GroundSpeed = FVector::Dist2D(Location, M_LastLocation) / DeltaTime;
	}
	M_LastLocation = Location;
	bM_HasLastLocation = true;
	return GroundSpeed;
}

void UAircraftVtolEnginesComponent::ApplyPitch(const float Pitch) const
{
	if (not GetIsValidEnginesComponent())
	{
		return;
	}
	// The tilt turns the engines about their own Y axis, on top of the rotation they were attached with.
	const FQuat TiltRotation = FRotator(Pitch, 0.f, 0.f).Quaternion();
	M_EnginesComponent->SetRelativeRotation(M_BaseRelativeRotation * TiltRotation);
}

bool UAircraftVtolEnginesComponent::GetIsValidAircraft() const
{
	if (M_Aircraft.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Aircraft"), TEXT("GetIsValidAircraft"),
	                                                             GetOwner());
	return false;
}

bool UAircraftVtolEnginesComponent::GetIsValidEnginesComponent() const
{
	if (IsValid(M_EnginesComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_EnginesComponent"),
	                                                             TEXT("GetIsValidEnginesComponent"), GetOwner());
	return false;
}
