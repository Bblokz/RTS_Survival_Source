// Copyright (C) Bas Blokzijl

#include "RTS_Survival/Weapons/WeaponTargetingData/WeaponTargetingData.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "RTS_Survival/Weapons/WeaponRangeData/WeaponRangeData.h"

namespace WeaponTargetingDataPrivate
{
	TAutoConsoleVariable<int32> CVarAntiAirLeadAim(
		TEXT("RTS.AntiAir.LeadAim"),
		1,
		TEXT("1: ground weapons aim ahead of moving aircraft. 0: they aim at the aircraft itself (A/B tests)."),
		ECVF_Default);
}

// Default fallback aim offsets (local space)
const FVector FWeaponTargetingData::M_FallbackOffsets[NumAimPoints] =
{
	FVector(0.f, 0.f, 100.f), // head/upper
	FVector(30.f, 0.f, 20.f), // right shoulder
	FVector(-30.f, 0.f, 20.f), // left shoulder
	FVector(0.f, 0.f, 20.f) // center/torso
};

FWeaponTargetingData::FWeaponTargetingData()
{
	M_LocalAimOffsets.Reserve(NumAimPoints);
	UseFallbackAimOffsets();
}

bool FWeaponTargetingData::WasKilledActorCurrentTarget(const AActor* KilledActor) const
{
	if (M_TargetMode != ETargetMode::Actor || not KilledActor)
	{
		return false;
	}
	return M_TargetActor && M_TargetActor == KilledActor;
}


void FWeaponTargetingData::InitTargetStruct(const int32 OwningPlayer, const UWorld* World)
{
	M_OwningPlayer = OwningPlayer;
	if (not FRTSNetRole::GetIsConnectedClient(World))
	{
		RerollSwitchThreshold();
	}
	// Keep current target mode as-is; just reseed selection cadence.
}

void FWeaponTargetingData::SetTargetActor(AActor* NewTarget)
{
	if (not NewTarget)
	{
		ResetTarget();
		return;
	}

	M_TargetMode = ETargetMode::Actor;
	M_TargetActor = NewTarget;
	// Whoever hands over a target has just judged it; it is only judged again once relations change.
	M_TargetRelationsVersion = FRTSPlayers::GetRelationsVersion();
	bM_IsAircraftTarget = FWeaponRangeData::GetIsAntiAirRangeTarget(NewTarget);
	M_AircraftVelocityEstimate = FAircraftLeadVelocityEstimate();
	if (bM_IsAircraftTarget)
	{
		SeedAircraftVelocityEstimate(NewTarget);
	}
	LoadAimOffsetsFromActor(NewTarget);

	M_SelectedIndex = 0;
	M_SwitchCounter = 0;
	RecomputeActiveWorldLocation();
	
	// DebugDraw(NewTarget->GetWorld());
	
}

void FWeaponTargetingData::SetTargetGround(const FVector& GroundWorldLocation)
{
	M_TargetMode = ETargetMode::Ground;
	M_TargetActor = nullptr;
	bM_IsAircraftTarget = false;
	M_AircraftVelocityEstimate = FAircraftLeadVelocityEstimate();
	M_GroundWorldLocation = GroundWorldLocation;

	M_SelectedIndex = 0;
	M_SwitchCounter = 0;
	RecomputeActiveWorldLocation();
}

void FWeaponTargetingData::ResetTarget()
{
	M_TargetMode = ETargetMode::None;
	M_TargetActor = nullptr;
	bM_IsAircraftTarget = false;
	M_AircraftVelocityEstimate = FAircraftLeadVelocityEstimate();
	M_GroundWorldLocation = FVector::ZeroVector;
	M_SelectedIndex = 0;
	M_SwitchCounter = 0;
	M_ActiveTargetLocation = FVector::ZeroVector;
}

FVector& FWeaponTargetingData::GetActiveTargetLocation()
{
	RecomputeActiveWorldLocation();
	return M_ActiveTargetLocation;
}

FVector FWeaponTargetingData::GetAircraftLeadAimLocation(const FVector& ShooterLocation,
                                                         const FAircraftLeadShot& LeadShot)
{
	RecomputeActiveWorldLocation();
	if (not GetIsAircraftTarget() || not GetIsValidTargetActor()
		|| WeaponTargetingDataPrivate::CVarAntiAirLeadAim.GetValueOnGameThread() == 0)
	{
		return M_ActiveTargetLocation;
	}
	UpdateAircraftVelocityEstimate();
	const float LeadSeconds = GetAircraftLeadSeconds(ShooterLocation, LeadShot);
	return M_ActiveTargetLocation + M_AircraftVelocityEstimate.Velocity * LeadSeconds;
}

void FWeaponTargetingData::SeedAircraftVelocityEstimate(const AActor* Target)
{
	const UWorld* World = IsValid(Target) ? Target->GetWorld() : nullptr;
	if (not World)
	{
		return;
	}
	// An aircraft pawn reports its movement component's velocity; it carries the first aim refresh.
	M_AircraftVelocityEstimate.Velocity = Target->GetVelocity();
	M_AircraftVelocityEstimate.LastSampledLocation = Target->GetActorLocation();
	M_AircraftVelocityEstimate.LastSampleSeconds = World->GetTimeSeconds();
	M_AircraftVelocityEstimate.bHasSample = true;
}

void FWeaponTargetingData::UpdateAircraftVelocityEstimate()
{
	using namespace DeveloperSettings::GameBalance::AntiAirLeadAim;
	const UWorld* World = M_TargetActor->GetWorld();
	if (not World)
	{
		return;
	}
	const double NowSeconds = World->GetTimeSeconds();
	const FVector Location = M_TargetActor->GetActorLocation();
	FAircraftLeadVelocityEstimate& Estimate = M_AircraftVelocityEstimate;
	const double ElapsedSeconds = NowSeconds - Estimate.LastSampleSeconds;
	if (not Estimate.bHasSample || ElapsedSeconds > MaxVelocitySampleAgeSeconds)
	{
		// Too old to tell how the aircraft flies now (the owner stopped asking for a while): restart the samples.
		SeedAircraftVelocityEstimate(M_TargetActor);
		return;
	}
	if (ElapsedSeconds < MinVelocitySampleSeconds)
	{
		return;
	}
	// Measured from positions, so it holds however the aircraft is moved (flight model, dives, scripted runs).
	const FVector MeasuredVelocity = (Location - Estimate.LastSampledLocation) / ElapsedSeconds;
	Estimate.Velocity = FMath::Lerp(Estimate.Velocity, MeasuredVelocity, NewVelocitySampleWeight);
	Estimate.LastSampledLocation = Location;
	Estimate.LastSampleSeconds = NowSeconds;
}

float FWeaponTargetingData::GetAircraftLeadSeconds(const FVector& ShooterLocation,
                                                   const FAircraftLeadShot& LeadShot) const
{
	using namespace DeveloperSettings::GameBalance::AntiAirLeadAim;
	const FVector& AircraftVelocity = M_AircraftVelocityEstimate.Velocity;
	float TimeOfFlightSeconds = 0.f;
	if (LeadShot.ProjectileSpeed > KINDA_SMALL_NUMBER)
	{
		FVector PredictedLocation = M_ActiveTargetLocation;
		for (int32 Pass = 0; Pass < InterceptPasses; ++Pass)
		{
			TimeOfFlightSeconds = FVector::Dist(ShooterLocation, PredictedLocation) / LeadShot.ProjectileSpeed;
			PredictedLocation = M_ActiveTargetLocation
				+ AircraftVelocity * (TimeOfFlightSeconds + AimRefreshCompensationSeconds);
		}
	}
	const float FullLeadSeconds = FMath::Min(TimeOfFlightSeconds + AimRefreshCompensationSeconds, MaxLeadSeconds);
	return FullLeadSeconds * FMath::Clamp(LeadShot.LeadFraction, 0.f, 1.f);
}

bool FWeaponTargetingData::GetIsTargetValid() const
{
	// Ground targeting is always valid as far as this struct is concerned.
	if (M_TargetMode == ETargetMode::Ground)
	{
		return true;
	}
	if (not RTSFunctionLibrary::RTSIsVisibleTarget(M_TargetActor, M_OwningPlayer))
	{
		return false;
	}
	return not GetHasTargetBecomeAllied();
}

bool FWeaponTargetingData::GetHasTargetBecomeAllied() const
{
	const uint32 RelationsVersion = FRTSPlayers::GetRelationsVersion();
	if (RelationsVersion == M_TargetRelationsVersion)
	{
		return false;
	}
	// A weapon whose own player is not known yet cannot judge; it keeps the target it was given.
	if (not FRTSPlayers::IsValidPlayer(M_OwningPlayer))
	{
		return false;
	}
	const int32 TargetOwner = FRTSPlayers::GetOwningPlayerOfActor(M_TargetActor);
	// Unowned and neutral targets (an ordered attack on a destructible) stay valid; only an owner that is now on
	// our side ends the engagement. The version is not stored then, so the target stays invalid until replaced.
	if (TargetOwner != INDEX_NONE && FRTSPlayers::AreAllied(M_OwningPlayer, TargetOwner))
	{
		return true;
	}
	M_TargetRelationsVersion = RelationsVersion;
	return false;
}

void FWeaponTargetingData::TickAimSelection()
{
	if (M_TargetMode != ETargetMode::Actor)
	{
		return; // only rotate aim points for actor targets
	}

	// Guard counter overrun in extremely long sessions.
	if (M_SwitchCounter >= M_MaxCounterBeforeReset)
	{
		M_SwitchCounter = 0;
		RerollSwitchThreshold();
	}

	++M_SwitchCounter;
	if (M_SwitchCounter > M_TargetCallCountSwitchAim)
	{
		M_SwitchCounter = 0;
		M_SelectedIndex = (M_SelectedIndex + 1) % NumAimPoints;
	}
	// Potentially uses the new index set above.
	RecomputeActorTargetLocationWithCurrentAimOffset();
}

void FWeaponTargetingData::LoadAimOffsetsFromActor(AActor* Target)
{
	M_LocalAimOffsets.Reset();

	if (IAimOffsetProvider* Provider = Cast<IAimOffsetProvider>(Target))
	{
		// Let the actor provide up to 4 local offsets; we fill missing with fallbacks.
		TArray<FVector> Provided;
		Provided.Reserve(NumAimPoints);
		Provider->GetAimOffsetPoints(Provided);

		const int32 Count = FMath::Clamp(Provided.Num(), 0, NumAimPoints);
		for (int32 i = 0; i < Count; ++i)
		{
			M_LocalAimOffsets.Add(Provided[i]);
		}
		for (int32 i = Count; i < NumAimPoints; ++i)
		{
			M_LocalAimOffsets.Add(M_FallbackOffsets[i]);
		}
		return;
	}

	UseFallbackAimOffsets();
}

void FWeaponTargetingData::UseFallbackAimOffsets()
{
	M_LocalAimOffsets.Reset();
	for (int32 i = 0; i < NumAimPoints; ++i)
	{
		M_LocalAimOffsets.Add(M_FallbackOffsets[i]);
	}
}

void FWeaponTargetingData::RecomputeActiveWorldLocation()
{
	switch (M_TargetMode)
	{
	case ETargetMode::Ground:
		M_ActiveTargetLocation = M_GroundWorldLocation;
		return;

	case ETargetMode::Actor:
		RecomputeActorTargetLocationWithCurrentAimOffset();
		return;

	case ETargetMode::None:
	default:
		M_ActiveTargetLocation = FVector::ZeroVector;
		return;
	}
}

void FWeaponTargetingData::RecomputeActorTargetLocationWithCurrentAimOffset()
{
	if (not GetIsValidTargetActor())
	{
		return;
	}

	// Off for every target but a ruin that falls in sections: an ordered attack keeps its aim point for as long as it lasts.
	const IAimOffsetProvider* const Provider = Cast<IAimOffsetProvider>(M_TargetActor.Get());
	if (Provider != nullptr && Provider->GetDoAimOffsetPointsChange())
	{
		LoadAimOffsetsFromActor(M_TargetActor);
	}

	const FTransform TargetTransform = M_TargetActor->GetActorTransform();
	const FVector LocalAimOffset = M_LocalAimOffsets.IsValidIndex(M_SelectedIndex)
			                            ? M_LocalAimOffsets[M_SelectedIndex]
			                            : M_FallbackOffsetInvalidIndex;
	M_ActiveTargetLocation = TargetTransform.TransformPosition(LocalAimOffset); // handles scale/mirror safely
}

void FWeaponTargetingData::RerollSwitchThreshold()
{
	// Random in [50..200] inclusive.
	M_TargetCallCountSwitchAim = FMath::RandRange(15, 25);
}

bool FWeaponTargetingData::GetIsValidTargetActor() const
{
	return IsValid(M_TargetActor);
}

void FWeaponTargetingData::DebugDraw(UWorld* World) const
{
	if (not World)
	{
		return;
	}
	const float ScaleSpheres = 5;
	if (M_TargetMode != ETargetMode::Actor || not GetIsValidTargetActor())
	{
		return;
	}

	const FTransform T = M_TargetActor->GetActorTransform();
	for (int32 i = 0; i < NumAimPoints; ++i)
	{
		const FVector WS = T.TransformPosition(M_LocalAimOffsets[i]);
		const bool bIsSel = (i == M_SelectedIndex);
		DrawDebugSphere(World, WS, (bIsSel ? 18.f : 10.f) * ScaleSpheres, 10, bIsSel ? FColor::Yellow : FColor::Blue,
		                false, 3.f, 0, 1.5f);
	}
}
