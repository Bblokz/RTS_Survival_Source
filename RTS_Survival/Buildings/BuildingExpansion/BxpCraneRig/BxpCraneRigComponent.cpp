// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "BxpCraneRigComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/GameUI/TrainingUI/Interface/Trainer.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogBxpCraneRig, Log, All);

namespace BxpCraneRigPrivate
{
	constexpr float GravityCmPerSecondSquared = 980.665f;
	// Slews shorter than this snap; shorter moves than the minimum still take it, so small turns don't jerk.
	constexpr float SnapSlewDeg = 0.5f;
	constexpr float MinSlewSeconds = 1.5f;
	constexpr float MinHoistSeconds = 0.6f;
	// The queue stops counting between two pits (the next pit has to stand first): keep working through such gaps.
	constexpr float WorkGraceSeconds = 2.f;
	// Idle at rest with the grab hanging still: check for work a few times a second instead of every frame.
	constexpr float IdleTickInterval = 0.25f;
	// Dead: only the building mesh's visibility is followed (a collapse hides it, then the actor goes).
	constexpr float FrozenTickInterval = 0.1f;
	constexpr float SettledSwingCm = 0.5f;
	constexpr float SettledSwingCmPerSecond = 1.f;
	// The swing is integrated in steps no longer than this, so a slow frame cannot blow it up.
	constexpr float MaxSwingStepSeconds = 1.f / 60.f;
	// Frames longer than this (hitches, the first frame after idle) don't feed the tip's acceleration.
	constexpr float MaxAccelerationSampleSeconds = 0.1f;

	const TCHAR* GetPhaseName(const EBxpCraneRigPhase Phase)
	{
		switch (Phase)
		{
		case EBxpCraneRigPhase::Idle: return TEXT("Idle");
		case EBxpCraneRigPhase::Slewing: return TEXT("Slewing");
		case EBxpCraneRigPhase::Lowering: return TEXT("Lowering");
		case EBxpCraneRigPhase::Holding: return TEXT("Holding");
		case EBxpCraneRigPhase::Raising: return TEXT("Raising");
		case EBxpCraneRigPhase::Returning: return TEXT("Returning");
		}
		return TEXT("Unknown");
	}

	UStaticMeshComponent* FindTaggedMesh(const AActor& Owner, const TCHAR* Tag)
	{
		TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Owner);
		const FName TagName(Tag);
		for (UStaticMeshComponent* Mesh : MeshComponents)
		{
			if (IsValid(Mesh) && Mesh->ComponentHasTag(TagName))
			{
				return Mesh;
			}
		}
		return nullptr;
	}

	void SetPartVisible(UStaticMeshComponent* Mesh, const bool bVisible)
	{
		if (IsValid(Mesh))
		{
			Mesh->SetVisibility(bVisible);
		}
	}
}

UBxpCraneRigComponent::UBxpCraneRigComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UBxpCraneRigComponent::InitRig()
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	using namespace BxpCraneRigPrivate;
	M_SlewMesh = FindTaggedMesh(*Owner, BxpCraneRigTags::Slew);
	M_RopeMesh = FindTaggedMesh(*Owner, BxpCraneRigTags::Rope);
	M_GrabMesh = FindTaggedMesh(*Owner, BxpCraneRigTags::Grab);
	if (not GetIsValidSlewMesh() || not GetIsValidRopeMesh() || not GetIsValidGrabMesh())
	{
		return;
	}
	M_SlewRest = M_SlewMesh->GetRelativeTransform();
	M_RopeTop = M_RopeMesh->GetRelativeLocation();
	M_RestRopeLengthCm = FVector::Dist(M_RopeTop, M_GrabMesh->GetRelativeLocation());
	for (UStaticMeshComponent* Part : {M_SlewMesh.Get(), M_RopeMesh.Get(), M_GrabMesh.Get()})
	{
		// The parts move every frame: nothing may stand on or trace against them (the base mesh keeps a block
		// over the turntable for every slew angle).
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
	}
	HideAtRest();
	UE_LOG(LogBxpCraneRig, Log, TEXT("RTS_CRANE_RIG init owner=%s stops=%d rope=%.1f cm"), *Owner->GetName(),
	       M_Stops.Num(), M_RestRopeLengthCm);
}

void UBxpCraneRigComponent::ShowAtRest()
{
	if (not M_SlewMesh.IsValid())
	{
		// Init found no parts (and reported it), or the owner has no crane.
		return;
	}
	ResetPose();
	bM_IsFrozen = false;
	BxpCraneRigPrivate::SetPartVisible(M_SlewMesh.Get(), true);
	BxpCraneRigPrivate::SetPartVisible(M_RopeMesh.Get(), true);
	BxpCraneRigPrivate::SetPartVisible(M_GrabMesh.Get(), true);
	bM_IsShown = true;
	SetComponentTickEnabled(true);
	UpdateTickRate();
}

void UBxpCraneRigComponent::HideAtRest()
{
	ResetPose();
	bM_IsFrozen = false;
	BxpCraneRigPrivate::SetPartVisible(M_SlewMesh.Get(), false);
	BxpCraneRigPrivate::SetPartVisible(M_RopeMesh.Get(), false);
	BxpCraneRigPrivate::SetPartVisible(M_GrabMesh.Get(), false);
	bM_IsShown = false;
	SetComponentTickEnabled(false);
}

void UBxpCraneRigComponent::Freeze()
{
	if (not bM_IsShown)
	{
		return;
	}
	bM_IsFrozen = true;
	SetComponentTickInterval(BxpCraneRigPrivate::FrozenTickInterval);
	SetComponentTickEnabled(true);
}

void UBxpCraneRigComponent::MirrorParentVisibility() const
{
	const UStaticMeshComponent* Slew = M_SlewMesh.Get();
	const USceneComponent* Parent = IsValid(Slew) ? Slew->GetAttachParent() : nullptr;
	if (not IsValid(Parent) || Parent->IsVisible() == Slew->IsVisible())
	{
		return;
	}
	const bool bVisible = Parent->IsVisible();
	BxpCraneRigPrivate::SetPartVisible(M_SlewMesh.Get(), bVisible);
	BxpCraneRigPrivate::SetPartVisible(M_RopeMesh.Get(), bVisible);
	BxpCraneRigPrivate::SetPartVisible(M_GrabMesh.Get(), bVisible);
}

void UBxpCraneRigComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                          FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not bM_IsShown || not M_SlewMesh.IsValid())
	{
		return;
	}
	if (bM_IsFrozen)
	{
		MirrorParentVisibility();
		return;
	}
	AdvancePhase(DeltaTime, UpdateIsOwnerWorking());
	UpdateSwing(DeltaTime);
	ApplyPose();
	UpdateTickRate();
}

bool UBxpCraneRigComponent::UpdateIsOwnerWorking()
{
	const UTrainerComponent* Trainer = GetOwnerTrainer();
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	if (bM_HasExternalWork || (IsValid(Trainer) && Trainer->GetIsActiveItemCountingDown()))
	{
		M_LastWorkTime = World->GetTimeSeconds();
		return true;
	}
	return M_LastWorkTime >= 0.f && World->GetTimeSeconds() - M_LastWorkTime < BxpCraneRigPrivate::WorkGraceSeconds;
}

UTrainerComponent* UBxpCraneRigComponent::GetOwnerTrainer() const
{
	ITrainer* Trainer = Cast<ITrainer>(GetOwner());
	return Trainer ? Trainer->GetTrainerComponent() : nullptr;
}

// ------------------------------------------------------------------------------------------------ work cycle

void UBxpCraneRigComponent::AdvancePhase(const float DeltaTime, const bool bIsWorking)
{
	M_PhaseTime += DeltaTime;
	const float Alpha = M_PhaseDuration > KINDA_SMALL_NUMBER
		                    ? FMath::Clamp(M_PhaseTime / M_PhaseDuration, 0.f, 1.f)
		                    : 1.f;
	switch (M_Phase)
	{
	case EBxpCraneRigPhase::Idle:
		AdvanceIdle(bIsWorking);
		return;
	case EBxpCraneRigPhase::Slewing:
		AdvanceSlew(bIsWorking, Alpha);
		return;
	case EBxpCraneRigPhase::Lowering:
		AdvanceLower(bIsWorking, Alpha);
		return;
	case EBxpCraneRigPhase::Holding:
		AdvanceHold(bIsWorking);
		return;
	case EBxpCraneRigPhase::Raising:
		AdvanceRaise(bIsWorking, Alpha);
		return;
	case EBxpCraneRigPhase::Returning:
		AdvanceReturn(bIsWorking, Alpha);
		return;
	}
}

void UBxpCraneRigComponent::AdvanceIdle(const bool bIsWorking)
{
	if (bIsWorking && M_Stops.Num() > 0)
	{
		BeginSlewToStop(0);
	}
}

void UBxpCraneRigComponent::AdvanceSlew(const bool bIsWorking, const float Alpha)
{
	if (not bIsWorking)
	{
		BeginReturn();
		return;
	}
	M_SlewYawDeg = FMath::Lerp(M_PhaseFrom, M_PhaseTo, FMath::SmoothStep(0.f, 1.f, Alpha));
	if (Alpha >= 1.f)
	{
		BeginLower();
	}
}

void UBxpCraneRigComponent::AdvanceLower(const bool bIsWorking, const float Alpha)
{
	if (not bIsWorking)
	{
		BeginRaise();
		return;
	}
	M_DropCm = FMath::Lerp(M_PhaseFrom, M_PhaseTo, FMath::SmoothStep(0.f, 1.f, Alpha));
	if (Alpha < 1.f)
	{
		return;
	}
	const float HoldSeconds = M_Stops.IsValidIndex(M_StopIndex) ? M_Stops[M_StopIndex].HoldSeconds : 0.f;
	BeginPhase(EBxpCraneRigPhase::Holding, M_DropCm, M_DropCm, HoldSeconds);
}

void UBxpCraneRigComponent::AdvanceHold(const bool bIsWorking)
{
	if (not bIsWorking || M_PhaseTime >= M_PhaseDuration)
	{
		BeginRaise();
	}
}

void UBxpCraneRigComponent::AdvanceRaise(const bool bIsWorking, const float Alpha)
{
	M_DropCm = FMath::Lerp(M_PhaseFrom, M_PhaseTo, FMath::SmoothStep(0.f, 1.f, Alpha));
	if (Alpha < 1.f)
	{
		return;
	}
	if (bIsWorking && M_Stops.Num() > 0)
	{
		BeginSlewToStop((M_StopIndex + 1) % M_Stops.Num());
		return;
	}
	BeginReturn();
}

void UBxpCraneRigComponent::AdvanceReturn(const bool bIsWorking, const float Alpha)
{
	if (bIsWorking && M_Stops.Num() > 0)
	{
		// Work came back on the way home: carry on to the stop it was heading for.
		BeginSlewToStop(M_StopIndex);
		return;
	}
	M_SlewYawDeg = FMath::Lerp(M_PhaseFrom, M_PhaseTo, FMath::SmoothStep(0.f, 1.f, Alpha));
	if (Alpha >= 1.f)
	{
		M_StopIndex = 0;
		BeginPhase(EBxpCraneRigPhase::Idle, 0.f, 0.f, 0.f);
	}
}

void UBxpCraneRigComponent::BeginSlewToStop(const int32 StopIndex)
{
	if (not M_Stops.IsValidIndex(StopIndex))
	{
		return;
	}
	using namespace BxpCraneRigPrivate;
	M_StopIndex = StopIndex;
	const float Target = M_Stops[StopIndex].SlewYawOffsetDeg;
	const float Degrees = FMath::Abs(Target - M_SlewYawDeg);
	const float Duration = Degrees < SnapSlewDeg
		                       ? 0.f
		                       : FMath::Max(MinSlewSeconds, Degrees / FMath::Max(M_SlewDegreesPerSecond, 1.f));
	BeginPhase(EBxpCraneRigPhase::Slewing, M_SlewYawDeg, Target, Duration);
}

void UBxpCraneRigComponent::BeginLower()
{
	const float Target = M_Stops.IsValidIndex(M_StopIndex) ? FMath::Max(0.f, M_Stops[M_StopIndex].DropCm) : 0.f;
	const float Duration = FMath::Max(BxpCraneRigPrivate::MinHoistSeconds,
	                                  FMath::Abs(Target - M_DropCm) / FMath::Max(M_HoistCmPerSecond, 1.f));
	BeginPhase(EBxpCraneRigPhase::Lowering, M_DropCm, Target, Duration);
}

void UBxpCraneRigComponent::BeginRaise()
{
	const float Duration = M_DropCm <= KINDA_SMALL_NUMBER
		                       ? 0.f
		                       : FMath::Max(BxpCraneRigPrivate::MinHoistSeconds,
		                                    M_DropCm / FMath::Max(M_HoistCmPerSecond, 1.f));
	BeginPhase(EBxpCraneRigPhase::Raising, M_DropCm, 0.f, Duration);
}

void UBxpCraneRigComponent::BeginReturn()
{
	using namespace BxpCraneRigPrivate;
	if (M_DropCm > KINDA_SMALL_NUMBER)
	{
		// The grab comes up before the crane turns.
		BeginRaise();
		return;
	}
	const float Degrees = FMath::Abs(M_SlewYawDeg);
	const float Duration = Degrees < SnapSlewDeg
		                       ? 0.f
		                       : FMath::Max(MinSlewSeconds, Degrees / FMath::Max(M_SlewDegreesPerSecond, 1.f));
	BeginPhase(EBxpCraneRigPhase::Returning, M_SlewYawDeg, 0.f, Duration);
}

void UBxpCraneRigComponent::BeginPhase(const EBxpCraneRigPhase NewPhase, const float From, const float To,
                                       const float Duration)
{
	if (NewPhase != M_Phase)
	{
		UE_LOG(LogBxpCraneRig, Log, TEXT("RTS_CRANE_RIG phase %s -> %s stop=%d yaw=%.1f drop=%.1f"),
		       BxpCraneRigPrivate::GetPhaseName(M_Phase), BxpCraneRigPrivate::GetPhaseName(NewPhase), M_StopIndex,
		       M_SlewYawDeg, M_DropCm);
	}
	M_Phase = NewPhase;
	M_PhaseFrom = From;
	M_PhaseTo = To;
	M_PhaseDuration = Duration;
	M_PhaseTime = 0.f;
}

// ------------------------------------------------------------------------------------------------ swing

FVector2D UBxpCraneRigComponent::GetTipInParentPlane() const
{
	const FQuat Slew = FQuat(FVector::UpVector, FMath::DegreesToRadians(M_SlewYawDeg)) * M_SlewRest.GetRotation();
	const FVector Tip = M_SlewRest.GetLocation() + Slew.RotateVector(M_SlewRest.GetScale3D() * M_RopeTop);
	return FVector2D(Tip.X, Tip.Y);
}

void UBxpCraneRigComponent::UpdateSwing(const float DeltaTime)
{
	using namespace BxpCraneRigPrivate;
	if (DeltaTime <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector2D Tip = GetTipInParentPlane();
	FVector2D TipVelocity = FVector2D::ZeroVector;
	FVector2D TipAcceleration = FVector2D::ZeroVector;
	if (M_Swing.bHasPreviousTip && DeltaTime <= MaxAccelerationSampleSeconds)
	{
		TipVelocity = (Tip - M_Swing.PreviousTip) / DeltaTime;
		TipAcceleration = (TipVelocity - M_Swing.PreviousTipVelocity) / DeltaTime;
	}
	M_Swing.PreviousTip = Tip;
	M_Swing.PreviousTipVelocity = TipVelocity;
	M_Swing.bHasPreviousTip = true;

	const float RopeLengthCm = FMath::Max(M_RestRopeLengthCm + M_DropCm, 1.f);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(DeltaTime / MaxSwingStepSeconds));
	const float StepSeconds = DeltaTime / Steps;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		StepSwing(StepSeconds, TipAcceleration, RopeLengthCm);
	}
}

void UBxpCraneRigComponent::StepSwing(const float StepSeconds, const FVector2D& TipAcceleration,
                                      const float RopeLengthCm)
{
	// Small-angle pendulum on the moving tip: the grab lags behind the tip's acceleration and swings back.
	const float Stiffness = BxpCraneRigPrivate::GravityCmPerSecondSquared / RopeLengthCm;
	const FVector2D Acceleration = -Stiffness * M_Swing.Offset - M_SwingDamping * M_Swing.Velocity - TipAcceleration;
	M_Swing.Velocity += Acceleration * StepSeconds;
	M_Swing.Offset += M_Swing.Velocity * StepSeconds;
	const float MaxOffset = RopeLengthCm * FMath::Sin(FMath::DegreesToRadians(M_MaxSwingDeg));
	if (M_Swing.Offset.Size() > MaxOffset)
	{
		M_Swing.Offset = M_Swing.Offset.GetSafeNormal() * MaxOffset;
		M_Swing.Velocity *= 0.5f;
	}
}

// ------------------------------------------------------------------------------------------------ pose

void UBxpCraneRigComponent::ApplyPose() const
{
	if (not M_SlewMesh.IsValid() || not M_RopeMesh.IsValid() || not M_GrabMesh.IsValid())
	{
		return;
	}
	const FQuat Slew = FQuat(FVector::UpVector, FMath::DegreesToRadians(M_SlewYawDeg)) * M_SlewRest.GetRotation();
	M_SlewMesh->SetRelativeRotation(Slew);

	const float RopeLengthCm = FMath::Max(M_RestRopeLengthCm + M_DropCm, 1.f);
	// The swing lives in the slew's parent frame; the rope and grab hang in the slew part's frame.
	const FVector LocalOffset = Slew.UnrotateVector(FVector(M_Swing.Offset.X, M_Swing.Offset.Y, 0.f));
	const float Down = FMath::Sqrt(FMath::Max(FMath::Square(RopeLengthCm) - LocalOffset.SizeSquared2D(), 1.f));
	const FVector HangDirection = FVector(LocalOffset.X, LocalOffset.Y, -Down).GetSafeNormal();
	const FQuat Hang = FQuat::FindBetweenNormals(FVector::DownVector, HangDirection);

	M_RopeMesh->SetRelativeLocationAndRotation(M_RopeTop, Hang);
	M_RopeMesh->SetRelativeScale3D(FVector(1.f, 1.f, RopeLengthCm / FMath::Max(M_RopeMeshLengthCm, 1.f)));
	M_GrabMesh->SetRelativeLocationAndRotation(M_RopeTop + HangDirection * RopeLengthCm, Hang);
}

void UBxpCraneRigComponent::ResetPose()
{
	M_Phase = EBxpCraneRigPhase::Idle;
	M_StopIndex = 0;
	M_PhaseTime = 0.f;
	M_PhaseDuration = 0.f;
	M_SlewYawDeg = 0.f;
	M_DropCm = 0.f;
	M_LastWorkTime = -1.f;
	M_Swing.Reset();
	ApplyPose();
}

void UBxpCraneRigComponent::UpdateTickRate()
{
	using namespace BxpCraneRigPrivate;
	const bool bIsSettled = M_Phase == EBxpCraneRigPhase::Idle
		&& M_Swing.Offset.Size() < SettledSwingCm && M_Swing.Velocity.Size() < SettledSwingCmPerSecond;
	SetComponentTickInterval(bIsSettled ? IdleTickInterval : 0.f);
	if (bIsSettled)
	{
		// The next frame-rate tick must not read the idle gap as a tip jump.
		M_Swing.bHasPreviousTip = false;
	}
}

// ------------------------------------------------------------------------------------------------ validators

bool UBxpCraneRigComponent::GetIsValidSlewMesh() const
{
	if (M_SlewMesh.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_SlewMesh (component tagged CraneSlew)",
	                                                             "GetIsValidSlewMesh", GetOwner());
	return false;
}

bool UBxpCraneRigComponent::GetIsValidRopeMesh() const
{
	if (M_RopeMesh.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_RopeMesh (component tagged CraneRope)",
	                                                             "GetIsValidRopeMesh", GetOwner());
	return false;
}

bool UBxpCraneRigComponent::GetIsValidGrabMesh() const
{
	if (M_GrabMesh.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_GrabMesh (component tagged CraneGrab)",
	                                                             "GetIsValidGrabMesh", GetOwner());
	return false;
}
