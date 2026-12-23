// Copyright (C) Bas Blokzijl - All rights reserved.

#include "AircraftJetExhaustComponent.h"

#include "AnimationRuntime.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftDeathComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftState/AircraftState.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
namespace AircraftJetExhaustPrivate
{
	// -JetExhaustLog: why a jet shows no flames (still loading, switched off out of sight, or not told to burn).
	void LogExhaust(const UNiagaraComponent& Exhaust, const bool bShouldBurn)
	{
		static const bool bIsRequested = FParse::Param(FCommandLine::Get(), TEXT("JetExhaustLog"));
		if (not bIsRequested)
		{
			return;
		}
		int32 Particles = 0;
		const FNiagaraSystemInstanceControllerConstPtr Controller = Exhaust.GetSystemInstanceController();
		if (Controller.IsValid() && Controller->GetSystemInstance_Unsafe() != nullptr)
		{
			for (const FNiagaraEmitterInstanceRef& Emitter : Controller->GetSystemInstance_Unsafe()->GetEmitters())
			{
				Particles += Emitter->GetNumParticles();
			}
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_JET_EXHAUST %s t=%.2f burn=%d active=%d ready=%d paused=%d managed=%d "
			       "particles=%d last_rendered=%.2f"),
		       *GetNameSafe(Exhaust.GetOwner()), Exhaust.GetWorld()->GetTimeSeconds(), bShouldBurn, Exhaust.IsActive(),
		       IsValid(Exhaust.GetAsset()) && Exhaust.GetAsset()->IsReadyToRun(), Exhaust.IsPaused(),
		       Exhaust.IsRegisteredWithScalabilityManager(), Particles, Exhaust.GetLastRenderTime());
	}
}
#endif

UAircraftJetExhaustComponent::UAircraftJetExhaustComponent()
{
	// Only looks whether the engines run; the effect itself follows the bone it is attached to.
	constexpr float StateCheckSeconds = 0.1f;
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = StateCheckSeconds;
}

void UAircraftJetExhaustComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Aircraft = Cast<AAircraftMaster>(GetOwner());
	USkeletalMeshComponent* const AircraftMesh = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (not M_Aircraft.IsValid() || not IsValid(ExhaustSystem) || not IsValid(AircraftMesh))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("UAircraftJetExhaustComponent on %s: needs an aircraft with a skeletal mesh, and an exhaust effect."),
			*GetOwner()->GetName()));
		SetComponentTickEnabled(false);
		return;
	}
	CreateExhaust(*AircraftMesh, Nozzle);
	CreateExhaust(*AircraftMesh, FVector(Nozzle.X, -Nozzle.Y, Nozzle.Z));
}

void UAircraftJetExhaustComponent::CreateExhaust(USkeletalMeshComponent& AircraftMesh, const FVector& NozzleLocation)
{
	// The effect blows along its local Z, the exhaust leaves the aircraft backwards.
	FTransform RelativeTransform(FRotationMatrix::MakeFromZ(-FVector::ForwardVector).ToQuat(), NozzleLocation);
	const USkinnedAsset* const Asset = AircraftMesh.GetSkinnedAsset();
	const int32 BoneIndex = IsValid(Asset) && not AttachBoneName.IsNone()
		                        ? Asset->GetRefSkeleton().FindBoneIndex(AttachBoneName)
		                        : INDEX_NONE;
	if (BoneIndex != INDEX_NONE)
	{
		RelativeTransform = RelativeTransform.GetRelativeTransform(
			FAnimationRuntime::GetComponentSpaceTransformRefPose(Asset->GetRefSkeleton(), BoneIndex));
	}
	UNiagaraComponent* const Exhaust = NewObject<UNiagaraComponent>(GetOwner());
	Exhaust->SetAutoActivate(false);
	Exhaust->SetAsset(ExhaustSystem);
	Exhaust->SetupAttachment(&AircraftMesh, BoneIndex != INDEX_NONE ? AttachBoneName : NAME_None);
	Exhaust->SetRelativeTransform(RelativeTransform);
	Exhaust->RegisterComponent();
	GetOwner()->AddInstanceComponent(Exhaust);
	M_Exhausts.Add(Exhaust);
}

bool UAircraftJetExhaustComponent::GetShouldBurn() const
{
	if (not M_Aircraft.IsValid())
	{
		return false;
	}
	const UAircraftDeathComponent* const Death = M_Aircraft->GetDeathComponent();
	const EAircraftLandingState State = M_Aircraft->GetLandedState();
	return State != EAircraftLandingState::Landed && State != EAircraftLandingState::None
		&& (not IsValid(Death) || Death->GetDeathPhase() == EAircraftDeathPhase::Alive);
}

void UAircraftJetExhaustComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                                 FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const bool bShouldBurn = GetShouldBurn();
#if RTS_WITH_MAP_TESTS
	if (M_Exhausts.Num() > 0 && IsValid(M_Exhausts[0]))
	{
		AircraftJetExhaustPrivate::LogExhaust(*M_Exhausts[0], bShouldBurn);
	}
#endif
	if (bShouldBurn == bM_AreBurning)
	{
		return;
	}
	bM_AreBurning = bShouldBurn;
	for (UNiagaraComponent* const Exhaust : M_Exhausts)
	{
		if (IsValid(Exhaust))
		{
			Exhaust->SetActive(bShouldBurn, bShouldBurn);
		}
	}
}
