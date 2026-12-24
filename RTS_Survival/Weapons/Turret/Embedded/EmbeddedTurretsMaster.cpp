// Copyright (C) 2020-2023 Bas Blokzijl - All rights reserved.


#include "RTS_Survival/Weapons/Turret/Embedded/EmbeddedTurretsMaster.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "RTS_Survival/Weapons/Turret/Embedded/EmbededTurretInterface.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace EmbeddedAssaultTurret
{
	constexpr float HullTurnRequestYawToleranceDegrees = 1.0f;
}


AEmbeddedTurretsMaster::AEmbeddedTurretsMaster():
	EmbeddedTurretMesh(nullptr),
	M_TurretHeight(0),
	bM_IsAssaultTurret(false),
	M_MaxYaw(0),
	M_MinYaw(0)
{
}

void AEmbeddedTurretsMaster::InitEmbeddedTurret(
    USkeletalMeshComponent* NewEmbeddedTurretMesh,
    const float TurretHeight,
    const bool bIsAssaultTurret,
    const float MinTurretYaw,
    const float MaxTurretYaw,
    TScriptInterface<IEmbeddedTurretInterface> NewEmbeddedOwner,
    const bool bIsArtillery,
    const float ArtilleryDistanceUseMaxPitch)
{
    EmbeddedTurretMesh = NewEmbeddedTurretMesh;
    M_TurretHeight = TurretHeight;
    bM_IsAssaultTurret = bIsAssaultTurret;
    M_MinYaw = MinTurretYaw;
    M_MaxYaw = MaxTurretYaw;
    EmbeddedOwner = NewEmbeddedOwner;
    bM_IsArtillery = bIsArtillery;
    M_ArtilleryDistanceUseMaxPitch = ArtilleryDistanceUseMaxPitch;
	ResetAssaultHullTurnState();

    // ---  cache base local yaw once for Idle_Base ---
    M_EmbeddedBaseLocalYaw = ComputeEmbeddedBaseLocalYaw();
    if (bM_IsAssaultTurret)
    {
        M_EmbeddedBaseLocalYaw = ClampYawToLimits(M_EmbeddedBaseLocalYaw);
    }
}

float AEmbeddedTurretsMaster::GetTurretYawLimit() const
{
	return M_MaxYaw;
}

bool AEmbeddedTurretsMaster::GetCanTraverseToLocation(const FVector& TargetLocation) const
{
	if (not GetHasFixedTraverseArc() || not GetIsValidEmbeddedTurretMesh())
	{
		return true;
	}

	const float LocalTargetYaw = GetTargetRotation(TargetLocation, GetTurretTransform().GetLocation()).Yaw;
	return LocalTargetYaw >= M_MinYaw && LocalTargetYaw <= M_MaxYaw;
}

bool AEmbeddedTurretsMaster::GetHasFixedTraverseArc() const
{
	return bIsFixedEmplacement && bM_IsAssaultTurret;
}

float AEmbeddedTurretsMaster::GetIdleAnimationYawTarget() const
{
	// Embedded yaw is local to the owner's mesh, not world yaw: the base class's world front would read as a random angle.
	const float FrontLocalYaw = GetEmbeddedFrontLocalYaw();
	if (not bM_IsAssaultTurret)
	{
		return PickIdleYawNearFront(FrontLocalYaw);
	}

	constexpr float IdleYawPaddingDegrees = 1.f;
	const float MinIdleYaw = M_MinYaw + IdleYawPaddingDegrees;
	const float MaxIdleYaw = M_MaxYaw - IdleYawPaddingDegrees;
	if (MinIdleYaw > MaxIdleYaw)
	{
		return FMath::Clamp(M_MinYaw, M_MinYaw, M_MaxYaw);
	}

	return PickIdleYawNearFront(FrontLocalYaw, MinIdleYaw, MaxIdleYaw);
}

float AEmbeddedTurretsMaster::GetIdleFrontYaw() const
{
	const float FrontLocalYaw = GetEmbeddedFrontLocalYaw();
	return bM_IsAssaultTurret ? ClampYawToLimits(FrontLocalYaw) : FrontLocalYaw;
}

float AEmbeddedTurretsMaster::GetEmbeddedFrontLocalYaw() const
{
	if (not GetIsValidEmbeddedTurretMesh())
	{
		return 0.f;
	}
	const AActor* const MeshOwner = EmbeddedTurretMesh->GetOwner();
	if (not IsValid(MeshOwner))
	{
		return 0.f;
	}
	// The owner faces where the vehicle drives; its forward in mesh space is the front whatever yaw the mesh was imported at.
	const FVector OwnerForwardInMeshSpace = EmbeddedTurretMesh->GetComponentTransform().InverseTransformVectorNoScale(
		MeshOwner->GetActorForwardVector());
	return OwnerForwardInMeshSpace.Rotation().Yaw;
}

void AEmbeddedTurretsMaster::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (RiseToFire.bUseMinPitchToFire)
	{
		LowerWhenIdle(DeltaSeconds);
	}
}

bool AEmbeddedTurretsMaster::GetIsElevatedToFire()
{
	if (not RiseToFire.bUseMinPitchToFire)
	{
		return true;
	}
	AdvanceShownPitch();
	// A limit above what the gun can reach would hold its fire forever.
	return M_ShownPitch >= FMath::Min(RiseToFire.MinPitchToFire, M_MaxTurretPitch) - KINDA_SMALL_NUMBER;
}

void AEmbeddedTurretsMaster::AdvanceShownPitch()
{
	const UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	const float ElapsedSeconds = static_cast<float>(NowSeconds - M_ShownPitchTimeSeconds);
	M_ShownPitchTimeSeconds = NowSeconds;
	M_ShownPitch = FMath::FInterpConstantTo(M_ShownPitch, TargetPitch, ElapsedSeconds,
	                                        RiseToFire.PitchDegreesPerSecond);
}

void AEmbeddedTurretsMaster::LowerWhenIdle(const float DeltaSeconds)
{
	if (HasValidTarget())
	{
		M_SecondsWithoutTarget = 0.f;
		return;
	}
	M_SecondsWithoutTarget += DeltaSeconds;
	if (M_SecondsWithoutTarget < RiseToFire.IdleSecondsBeforeLowering
		|| FMath::IsNearlyEqual(TargetPitch, M_MinTurretPitch))
	{
		return;
	}
	UpdateTargetPitchCPP(M_MinTurretPitch);
}

void AEmbeddedTurretsMaster::BeginPlay()
{
	Super::BeginPlay();
}

FTransform AEmbeddedTurretsMaster::GetTurretTransform() const
{
	if (EmbeddedOwner.GetObject() != nullptr && IsValid(EmbeddedTurretMesh))
	{
		FTransform TurretTransform = EmbeddedTurretMesh->GetComponentTransform();
		FRotator TurretRotator = TurretTransform.Rotator();
		TurretRotator.Yaw = GetEmbeddedTurretYaw();
		TurretTransform.SetRotation(TurretRotator.Quaternion());

		FVector TurretLocation = TurretTransform.GetLocation();
		TurretLocation.Z += M_TurretHeight;
		TurretTransform.SetLocation(TurretLocation);
		return TurretTransform;
	}
	RTSFunctionLibrary::PrintString("TANK DOES NOT IMPLEMENT EMBEDDED TURRET INTERFACE"
		"\n OR MESH IS NOT VALID");
	return FTransform();
}

FRotator AEmbeddedTurretsMaster::GetTargetRotation(const FVector& TargetLocation, const FVector& TurretLocation) const
{
	// The owner's mesh is gone while a dying vehicle tears down; an engage order then must not dereference it.
	if (not IsValid(EmbeddedTurretMesh))
	{
		return FRotator::ZeroRotator;
	}
	// Transform the target location into the turret's local space
	const FVector LocalTargetLocation = EmbeddedTurretMesh->GetComponentTransform().InverseTransformPosition(
		TargetLocation);

	// Calculate the rotation that makes a forward vector point at the target location. In this case
	// we effectively calculate the rotation from the local forward direction which is the zero vector in local space.
	return UKismetMathLibrary::FindLookAtRotation(FVector::ZeroVector, LocalTargetLocation);
}

void AEmbeddedTurretsMaster::UpdateTargetPitchCPP(float NewPitch)
{
	// Base desired pitch from the look-at result, clamped to turret limits.
	float DesiredPitch = FMath::Clamp(NewPitch, M_MinTurretPitch, M_MaxTurretPitch);

	// Artillery: if target is far enough, force max pitch for arc shots (works for Actor or Ground).
	if (bM_IsArtillery && HasValidTarget())
	{
		const FVector TurretLoc = GetTurretTransform().GetLocation();
		const FVector TgtLoc    = GetActiveTargetLocation();
		const float   Distance  = FVector::Dist(TgtLoc, TurretLoc);

		if (Distance > M_ArtilleryDistanceUseMaxPitch)
		{
			DesiredPitch = M_MaxTurretPitch;
		}
	}

	if (RiseToFire.bUseMinPitchToFire)
	{
		// The gun moved towards the old target until now.
		AdvanceShownPitch();
	}
	// Store on master for weapons to consume.
	TargetPitch = DesiredPitch;

	// Drive the embedded owner anim/logic.
	if (EmbeddedOwner.GetObject() != nullptr)
	{
		IEmbeddedTurretInterface::Execute_UpdateTargetPitch(EmbeddedOwner.GetObject(), TargetPitch);
	}

	if constexpr (DeveloperSettings::Debugging::GEmbedded_Turret_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Original pitch: " + FString::SanitizeFloat(NewPitch));
		RTSFunctionLibrary::PrintString("New calculated pitch: " + FString::SanitizeFloat(TargetPitch));
	}
}


void AEmbeddedTurretsMaster::RotateTurret(const float DeltaTime)
{
    if (!GetIsValidEmbeddedOwner())
    {
        RTSFunctionLibrary::PrintString("TANK DOES NOT IMPLEMENT EMBEDDED TURRET INTERFACE");
        return;
    }

    // Detect Idle_Base “mode”: no valid target + Idle_Base policy
    const bool bIsIdleBase =
        (IdleAnimationState.M_IdleTurretRotationType == EIdleRotation::Idle_Base) && !HasValidTarget();

    if (bIsIdleBase)
    {
        // Set the local base target once (no continuous recompute)
        if (!bM_UseLocalIdleBaseTarget_Embedded)
        {
            SetEmbeddedIdleBaseTarget();
        }

        // Fall through to your existing rotation using LocalTargetYaw = M_TargetRotator.Yaw
        // (this keeps the smooth rotation behaviour)
    }
    else
    {
        // Any active targeting mode or different idle policy => let normal logic run
        bM_UseLocalIdleBaseTarget_Embedded = false;
        if (IdleAnimationState.bM_IsRecentringToFront && not HasValidTarget())
        {
            // A selected idle unit: turn back to the front, re-read each tick as the hull may turn.
            SteeringState.M_TargetRotator = FRotator(0.f, GetIdleFrontYaw(), 0.f);
        }
    }

    const FRotator Current = GetTurretTransform().Rotator();
    const float CurrentYaw = Current.Yaw;
    const float LocalTargetYaw = SteeringState.M_TargetRotator.Yaw;

    const float DeltaAngle = FMath::FindDeltaAngleDegrees(CurrentYaw, LocalTargetYaw);
    if (bM_IsAssaultTurret)
    {
        AssaultTurretRotation(CurrentYaw, LocalTargetYaw, DeltaAngle, DeltaTime);
        return;
    }

    bM_IsRotatedToEngage = FMath::Abs(DeltaAngle) <= AllowedDegreesOffTarget;
    NormalTurretRotation(CurrentYaw, LocalTargetYaw, DeltaAngle, DeltaTime);
}

void AEmbeddedTurretsMaster::NormalTurretRotation(
	const float& CurrentYaw,
	const float& LocalTargetYaw,
	const float& DeltaAngle,
	const float& DeltaTime)
{
	// RTSFunctionLibrary::PrintString("DeltaAngle: " + FString::SanitizeFloat(DeltaAngle));
	// RTSFunctionLibrary::PrintString("LocalTargetyaw: " + FString::SanitizeFloat(LocalTargetYaw));
	const float KitRotationSpeed = RotationSpeed * M_FieldKitTraverseMultiplier;
	if (FMath::Abs(DeltaAngle) <= DeltaTime * KitRotationSpeed)
	{
		// Embedded Owner is check for validity beforehand.
		SetEmbeddedTurretYaw(LocalTargetYaw);
		bM_IsRotatedToEngage = true;
		StopTurretRotation();
		return;
	}
	// Positive or negative direction.
	const int direction = FMath::Sign(DeltaAngle);
	const float yawIncreaseFactor = KitRotationSpeed * direction * DeltaTime;
	// Set the new turret angle using the interface method.
	// Embedded Owner is checked for validity beforehand.
	SetEmbeddedTurretYaw(CurrentYaw + yawIncreaseFactor);
	if constexpr (DeveloperSettings::Debugging::GEmbedded_Turret_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Rotating", FColor::Purple);
		RTSFunctionLibrary::PrintString("Target yaw :" + FString::SanitizeFloat(LocalTargetYaw)
		                                + "\n current yaw: " + FString::SanitizeFloat(CurrentYaw), FColor::Red);
	}
}

void AEmbeddedTurretsMaster::AssaultTurretRotation(
	const float& CurrentYaw,
	const float& LocalTargetYaw,
	const float& DeltaAngle,
	const float& DeltaTime)

{
	const bool bTargetWithinYawLimits = LocalTargetYaw >= M_MinYaw && LocalTargetYaw <= M_MaxYaw;
	if (bTargetWithinYawLimits)
	{
		ResetAssaultHullTurnState();
		NormalTurretRotation(CurrentYaw, LocalTargetYaw, DeltaAngle, DeltaTime);
		return;
	}

	if (M_LatchedYawLimitSide == EEmbeddedAssaultYawLimitSide::None)
	{
		M_LatchedYawLimitSide = LocalTargetYaw > M_MaxYaw
			? EEmbeddedAssaultYawLimitSide::Maximum
			: EEmbeddedAssaultYawLimitSide::Minimum;
	}

	const float LatchedLimitYaw = M_LatchedYawLimitSide == EEmbeddedAssaultYawLimitSide::Maximum
		? M_MaxYaw
		: M_MinYaw;
	SetEmbeddedTurretYaw(LatchedLimitYaw);
	bM_IsRotatedToEngage = false;
	bM_IsFullyRotatedToTarget = false;

	if (bIsTargetRotatorUpdated)
	{
		// A fixed emplacement holds at its limit; there is no base to turn.
		if (not bIsFixedEmplacement)
		{
			RequestHullTurnForOutOfBoundsTarget(LocalTargetYaw);
		}
		bIsTargetRotatorUpdated = false;
	}

	if constexpr (DeveloperSettings::Debugging::GEmbedded_Turret_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Rotating", FColor::Purple);
		RTSFunctionLibrary::PrintString("Target yaw :" + FString::SanitizeFloat(LocalTargetYaw)
		                                + "\n current yaw: " + FString::SanitizeFloat(CurrentYaw), FColor::Red);
	}
}

void AEmbeddedTurretsMaster::RequestHullTurnForOutOfBoundsTarget(const float LocalTargetYaw)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidEmbeddedTurretMesh())
	{
		return;
	}

	const float OwnerWorldYaw = EmbeddedTurretMesh->GetComponentRotation().Yaw;
	const float RequestedHullWorldYaw = FRotator::NormalizeAxis(OwnerWorldYaw + LocalTargetYaw);
	if (M_LastRequestedHullWorldYaw.IsSet())
	{
		const float RequestDeltaDegrees = FMath::FindDeltaAngleDegrees(
			M_LastRequestedHullWorldYaw.GetValue(),
			RequestedHullWorldYaw);
		if (FMath::Abs(RequestDeltaDegrees)
			<= EmbeddedAssaultTurret::HullTurnRequestYawToleranceDegrees)
		{
			return;
		}
	}

	const bool bHullTurnAccepted = IEmbeddedTurretInterface::Execute_TurnBase(
		EmbeddedOwner.GetObject(),
		LocalTargetYaw);
	if (bHullTurnAccepted)
	{
		M_LastRequestedHullWorldYaw = RequestedHullWorldYaw;
	}
}

void AEmbeddedTurretsMaster::ResetAssaultHullTurnState()
{
	M_LatchedYawLimitSide = EEmbeddedAssaultYawLimitSide::None;
	M_LastRequestedHullWorldYaw.Reset();
}

float AEmbeddedTurretsMaster::ComputeEmbeddedBaseLocalYaw() const
{
    // Fallback: the mesh’s current relative yaw (still local to its parent).
    if (GetIsValidEmbeddedTurretMesh())
    {
        return EmbeddedTurretMesh->GetRelativeRotation().Yaw;
    }

    // Safe default
    return 0.f;
}

void AEmbeddedTurretsMaster::RefreshIdleBaseLocalYaw()
{
	M_EmbeddedBaseLocalYaw = ComputeEmbeddedBaseLocalYaw();
	if (bM_IsAssaultTurret)
	{
		M_EmbeddedBaseLocalYaw = ClampYawToLimits(M_EmbeddedBaseLocalYaw);
	}
	// An idle gun that already rests on the old yaw takes the new one on its next turn.
	bM_UseLocalIdleBaseTarget_Embedded = false;
}

float AEmbeddedTurretsMaster::ClampYawToLimits(const float InYaw) const
{
    // If you use wrap-around yaw (-180..180), keep that scheme; otherwise simple clamp.
    return FMath::Clamp(InYaw, M_MinYaw, M_MaxYaw);
}

void AEmbeddedTurretsMaster::SetEmbeddedIdleBaseTarget()
{
	ResetAssaultHullTurnState();
	const float BaseYaw = bM_IsAssaultTurret
        ? ClampYawToLimits(M_EmbeddedBaseLocalYaw)
        : M_EmbeddedBaseLocalYaw;

    // Use the inherited target rotator: embedded rotation code already reads its .Yaw as a LOCAL yaw target
    SteeringState.M_TargetRotator = FRotator(0.f, BaseYaw, 0.f);
    bM_UseLocalIdleBaseTarget_Embedded = true;

    // We’ll rotate smoothly in RotateTurret() using your existing paths.
    bM_IsRotatedToEngage = false;
    bM_IsFullyRotatedToTarget = false;
}

void AEmbeddedTurretsMaster::SetEmbeddedTurretYaw(const float NewYaw)
{
	M_TrackedTurretYaw = NewYaw;
	if (GetIsValidEmbeddedOwner())
	{
		IEmbeddedTurretInterface::Execute_SetTurretAngle(EmbeddedOwner.GetObject(), NewYaw);
	}
}

float AEmbeddedTurretsMaster::GetEmbeddedTurretWorldYaw() const
{
	const float MeshWorldYaw = IsValid(EmbeddedTurretMesh)
		? EmbeddedTurretMesh->GetComponentRotation().Yaw
		: GetActorRotation().Yaw;
	return FRotator::NormalizeAxis(MeshWorldYaw + GetEmbeddedTurretYaw());
}

float AEmbeddedTurretsMaster::GetEmbeddedTurretYaw() const
{
	if (bTrackYawOnTurret || not GetIsValidEmbeddedOwner())
	{
		return M_TrackedTurretYaw;
	}
	return IEmbeddedTurretInterface::Execute_GetCurrentTurretAngle(EmbeddedOwner.GetObject());
}
