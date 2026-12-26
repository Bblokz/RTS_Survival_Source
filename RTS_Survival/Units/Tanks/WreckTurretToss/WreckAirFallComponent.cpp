// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckAirFallComponent.h"

#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavRelevantComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckPartFlightComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogWreckAirFall, Log, All);

namespace WreckAirFallConstants
{
	// The wreck is put on the ground after this long. Together with the toppling it stays below the 8 seconds the
	// host tells its clients every move of a new wreck.
	constexpr float MaxFallSeconds = 6.f;
	// Ground is searched from this far above the wreck, so a hill it flies into is found too.
	constexpr float GroundTraceUp = 1000.f;
	constexpr float GroundTraceDown = 200000.f;
	constexpr int32 MaxSkippedMovableHits = 3;

	// Tumble around a random level axis and around the vertical (deg/s).
	constexpr float MinTumbleDegrees = 10.f;
	constexpr float MaxTumbleDegrees = 24.f;
	constexpr float MaxSpinDegrees = 18.f;
	// It never lands further over than this, so it can topple back onto its tracks.
	constexpr float MaxTiltDegrees = 50.f;

	constexpr float ToppleDegreesPerSecond = 90.f;
	constexpr float MinSettleSeconds = 0.2f;
	constexpr float MaxSettleSeconds = 0.8f;
	// Share of the horizontal speed the wreck slides on with after it hit the ground.
	constexpr float SkidSpeedShare = 0.35f;
	// A heavy hull presses a little into the ground.
	constexpr float RestSinkCm = 6.f;

	// Slower landings (the aircraft stood on the ground) make no thud.
	constexpr float MinThudSpeed = 400.f;
	constexpr ERTS_ExplosionType LandingExplosionType = ERTS_ExplosionType::Medium;

	// A copy counts as in the air above this height and as landed below the tolerance (it moves in whole cm).
	constexpr float CopyInAirHeight = 200.f;
	constexpr float CopyLandedTolerance = 20.f;
	constexpr float MaxFollowSeconds = 12.f;
	// The host's wreck still topples for a moment after the copy touched the ground.
	constexpr float FollowSecondsAfterLanding = 2.f;

	// ---- Physics body ----
	constexpr float BodyMassKg = 25000.f;
	constexpr float BodyAngularDamping = 0.3f;
	// Share of the half height the centre of mass lies below the middle: a tank is heavy at its tracks.
	constexpr float CentreOfMassDrop = 0.4f;
	constexpr float StillSpeed = 15.f;
	constexpr float StillDegrees = 5.f;
	constexpr float StillSecondsUntilRest = 0.25f;
	// Stays below the 8 seconds the host tells its clients every move of a new wreck.
	constexpr float MaxSimulationSeconds = 7.f;
	// Higher above the ground than this it lies on a roof or a tree, and would hang in the air once that is gone.
	constexpr double MaxRestHeight = 100.;

	// Overlay material parameter of the burn marks (M_WreckChar_Overlay).
	const FName CharCentreParam = TEXT("CharCentre");
}

namespace WreckAirFallHelpers
{
	/** @return Whether this mesh is still part of the wreck; thrown parts are detached and fly by themselves. */
	bool GetIsPartOfWreck(const UStaticMeshComponent& Mesh, const USceneComponent* Root)
	{
		return IsValid(Mesh.GetStaticMesh()) && Mesh.GetVisibleFlag() && not Mesh.bHiddenInGame
			&& (&Mesh == Root || Mesh.GetAttachParent() != nullptr);
	}

	FTransform GetUnscaledTransform(const AActor& Actor)
	{
		return FTransform(Actor.GetActorQuat(), Actor.GetActorLocation());
	}
}

UWreckAirFallComponent::UWreckAirFallComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// After the physics engine moved the body, or the wreck is always a frame behind it.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UWreckAirFallComponent* UWreckAirFallComponent::AddToWreck(AActor* Wreck)
{
	// Other actors of a death are effects or loose debris that move by themselves.
	if (not IsValid(Wreck) || not Wreck->IsA<ADestructableEnvActor>())
	{
		return nullptr;
	}
	if (UWreckAirFallComponent* const Existing = Wreck->FindComponentByClass<UWreckAirFallComponent>())
	{
		return Existing;
	}
	UWreckAirFallComponent* const AirFall = NewObject<UWreckAirFallComponent>(Wreck);
	Wreck->AddInstanceComponent(AirFall);
	AirFall->RegisterComponent();
	return AirFall;
}

bool UWreckAirFallComponent::GetFallsFromAir(const AActor* Wreck)
{
	return IsValid(Wreck) && Wreck->FindComponentByClass<UWreckAirFallComponent>() != nullptr;
}

void UWreckAirFallComponent::StartFall(const FVector& CarrierVelocity)
{
	AActor* const Wreck = GetOwner();
	if (M_Phase != EWreckAirFallPhase::Waiting || not IsValid(Wreck) || not IsValid(Wreck->GetRootComponent()))
	{
		return;
	}
	Wreck->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	MeasureWreck();
	if (not FindGround(M_State.Centre, M_Ground))
	{
		M_Phase = EWreckAirFallPhase::Done;
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("UWreckAirFallComponent::StartFall - no ground below wreck %s; it is removed."), *Wreck->GetName()));
		// Not at once: the caller still works with the wreck.
		constexpr float RemoveSeconds = 0.1f;
		Wreck->SetLifeSpan(RemoveSeconds);
		return;
	}
	M_State.Velocity = FVector(CarrierVelocity.X, CarrierVelocity.Y, FMath::Min(CarrierVelocity.Z, 0.0));
	StartTumble();
	CollectCharMaterials();
	SuspendGroundUse();
	const bool bSimulates = StartSimulation();
	M_Phase = bSimulates ? EWreckAirFallPhase::Simulating : EWreckAirFallPhase::Falling;
	SetComponentTickEnabled(true);
	UE_LOG(LogWreckAirFall, Log, TEXT("RTS_WAF fall wreck=%s height=%.0f velocity=%s physics=%d"), *Wreck->GetName(),
	       M_State.Centre.Z - M_Ground.Point.Z, *M_State.Velocity.ToCompactString(), bSimulates);
}

void UWreckAirFallComponent::FollowHost()
{
	if (M_Phase != EWreckAirFallPhase::Waiting || not IsValid(GetOwner()))
	{
		return;
	}
	MeasureWreck();
	CollectCharMaterials();
	M_FollowSecondsLeft = WreckAirFallConstants::MaxFollowSeconds;
	M_Phase = EWreckAirFallPhase::Following;
	SetComponentTickEnabled(true);
}

void UWreckAirFallComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                           FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AActor* const Wreck = GetOwner();
	if (not IsValid(Wreck) || Wreck->IsActorBeingDestroyed())
	{
		return;
	}
	switch (M_Phase)
	{
	case EWreckAirFallPhase::Simulating:
		TickSimulating(DeltaTime);
		break;
	case EWreckAirFallPhase::Falling:
		TickFalling(DeltaTime);
		break;
	case EWreckAirFallPhase::Settling:
		TickSettling(DeltaTime);
		break;
	case EWreckAirFallPhase::Following:
		TickFollowing(DeltaTime);
		break;
	default:
		break;
	}
	MoveCharMaterials();
	if (M_Phase == EWreckAirFallPhase::Done)
	{
		SetComponentTickEnabled(false);
	}
}

void UWreckAirFallComponent::MeasureWreck()
{
	const AActor* const Wreck = GetOwner();
	const FTransform WreckTransform = WreckAirFallHelpers::GetUnscaledTransform(*Wreck);
	// The largest mesh is the hull; a long gun or a box around all parts would keep the wreck off the ground.
	FBox BodyBox(ForceInit);
	double LowestZ = TNumericLimits<double>::Max();
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(Wreck);
	for (const UStaticMeshComponent* const Mesh : Meshes)
	{
		if (not IsValid(Mesh) || not WreckAirFallHelpers::GetIsPartOfWreck(*Mesh, Wreck->GetRootComponent()))
		{
			continue;
		}
		const FBox MeshBox = Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(
			Mesh->GetComponentTransform().GetRelativeTransform(WreckTransform));
		LowestZ = FMath::Min(LowestZ, MeshBox.Min.Z);
		if (not BodyBox.IsValid || MeshBox.GetVolume() > BodyBox.GetVolume())
		{
			BodyBox = MeshBox;
		}
	}
	if (BodyBox.IsValid)
	{
		// Separate wheels and tracks carry the hull.
		BodyBox.Min.Z = LowestZ;
		M_Body.LocalCentre = BodyBox.GetCenter();
		M_Body.Extent = BodyBox.GetExtent();
	}
	M_State.Rotation = WreckTransform.GetRotation();
	M_State.Centre = WreckTransform.TransformPosition(M_Body.LocalCentre);
}

void UWreckAirFallComponent::StartTumble()
{
	using namespace WreckAirFallConstants;
	const UWorld* const World = GetWorld();
	const float Height = static_cast<float>(M_State.Centre.Z - M_Ground.Point.Z
		- FWreckAirFallMath::GetReach(M_Body.Extent, M_State.Rotation, FVector::UpVector));
	const float FallSeconds = FWreckAirFallMath::GetFallSeconds(Height, static_cast<float>(M_State.Velocity.Z),
	                                                            IsValid(World) ? World->GetGravityZ() : 0.f);
	const float Tumble = FWreckAirFallMath::LimitTumbleSpeed(FMath::FRandRange(MinTumbleDegrees, MaxTumbleDegrees),
	                                                         FallSeconds, MaxTiltDegrees);
	constexpr float FullCircleDegrees = 360.f;
	const FVector LevelAxis = FRotator(0.f, FMath::FRandRange(0.f, FullCircleDegrees), 0.f).Vector();
	M_State.TumbleDegrees = LevelAxis * Tumble
		+ FVector::UpVector * FMath::FRandRange(-MaxSpinDegrees, MaxSpinDegrees);
}

bool UWreckAirFallComponent::StartSimulation()
{
	using namespace WreckAirFallConstants;
	AActor* const Wreck = GetOwner();
	if (M_Body.Extent.GetMin() <= UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	M_PhysicsBody = NewObject<UBoxComponent>(Wreck);
	M_PhysicsBody->SetCanEverAffectNavigation(false);
	M_PhysicsBody->SetGenerateOverlapEvents(false);
	M_PhysicsBody->InitBoxExtent(M_Body.Extent);
	M_PhysicsBody->SetCollisionObjectType(ECC_PhysicsBody);
	M_PhysicsBody->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	// The ground and buildings. Units and the aircraft that comes down with it must not be hit.
	M_PhysicsBody->SetCollisionResponseToAllChannels(ECR_Ignore);
	M_PhysicsBody->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	M_PhysicsBody->SetWorldLocationAndRotation(M_State.Centre, M_State.Rotation);
	M_PhysicsBody->BodyInstance.bUseCCD = true;
	M_PhysicsBody->RegisterComponent();
	M_PhysicsBody->SetSimulatePhysics(true);
	if (not M_PhysicsBody->IsSimulatingPhysics())
	{
		StopSimulation();
		return false;
	}
	const TInlineComponentArray<UPrimitiveComponent*> Parts(Wreck);
	for (UPrimitiveComponent* const Part : Parts)
	{
		// Thrown parts already fly by themselves.
		if (Part == M_PhysicsBody || Part->IsSimulatingPhysics() || not Part->IsPhysicsCollisionEnabled())
		{
			continue;
		}
		M_SuspendedCollision.Add(Part, Part->GetCollisionEnabled());
		Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	M_PhysicsBody->SetMassOverrideInKg(NAME_None, BodyMassKg);
	M_PhysicsBody->SetCenterOfMass(FVector(0., 0., -CentreOfMassDrop * M_Body.Extent.Z));
	M_PhysicsBody->SetAngularDamping(BodyAngularDamping);
	M_PhysicsBody->SetPhysicsLinearVelocity(M_State.Velocity);
	M_PhysicsBody->SetPhysicsAngularVelocityInDegrees(M_State.TumbleDegrees);
	return true;
}

void UWreckAirFallComponent::TickSimulating(const float DeltaTime)
{
	using namespace WreckAirFallConstants;
	if (not IsValid(M_PhysicsBody))
	{
		M_Phase = EWreckAirFallPhase::Falling;
		return;
	}
	const FVector OldCentre = M_State.Centre;
	const double OldFallSpeed = -M_State.Velocity.Z;
	M_State.ElapsedSeconds += DeltaTime;
	M_State.Centre = M_PhysicsBody->GetComponentLocation();
	M_State.Rotation = M_PhysicsBody->GetComponentQuat();
	M_State.Velocity = M_PhysicsBody->GetPhysicsLinearVelocity();
	if (not FindGround(FVector(M_State.Centre.X, M_State.Centre.Y, FMath::Max(OldCentre.Z, M_State.Centre.Z)), M_Ground))
	{
		// Past the edge of the map: straight down from here, onto the ground found last.
		M_State.Centre.X = OldCentre.X;
		M_State.Centre.Y = OldCentre.Y;
		M_State.Velocity = FVector(0., 0., M_State.Velocity.Z);
		StopSimulation();
		M_Phase = EWreckAirFallPhase::Falling;
		return;
	}
	const double Height = GetHeightAboveGround();
	if (not bM_HasPlayedLanding && Height <= CopyLandedTolerance)
	{
		bM_HasPlayedLanding = true;
		if (FMath::Max(OldFallSpeed, -M_State.Velocity.Z) >= MinThudSpeed)
		{
			PlayLanding();
		}
	}
	const bool bIsStill = M_State.Velocity.Size() <= StillSpeed
		&& M_PhysicsBody->GetPhysicsAngularVelocityInDegrees().Size() <= StillDegrees;
	// Not in the first moment: a body only just let go is slow as well.
	M_StillSeconds = bIsStill ? M_StillSeconds + DeltaTime : 0.f;
	const bool bIsBelowGround = Height < -2. * M_Body.Extent.GetMax();
	ApplyPose();
	if (bIsBelowGround || M_StillSeconds >= StillSecondsUntilRest || M_State.ElapsedSeconds >= MaxSimulationSeconds)
	{
		EndSimulation();
	}
}

double UWreckAirFallComponent::GetHeightAboveGround() const
{
	return M_State.Centre.Z - M_Ground.Point.Z
		- FWreckAirFallMath::GetReach(M_Body.Extent, M_State.Rotation, FVector::UpVector);
}

void UWreckAirFallComponent::EndSimulation()
{
	using namespace WreckAirFallConstants;
	const double Height = GetHeightAboveGround();
	StopSimulation();
	if (FMath::Abs(Height) <= MaxRestHeight)
	{
		FinishLanding();
		return;
	}
	UE_LOG(LogWreckAirFall, Log, TEXT("RTS_WAF drops on wreck=%s height=%.0f"), *GetNameSafe(GetOwner()), Height);
	// Through what holds it up, onto the ground.
	M_State.Velocity = FVector::ZeroVector;
	M_State.TumbleDegrees = FVector::ZeroVector;
	M_State.ElapsedSeconds = 0.f;
	M_Phase = EWreckAirFallPhase::Falling;
}

void UWreckAirFallComponent::StopSimulation()
{
	if (IsValid(M_PhysicsBody))
	{
		M_PhysicsBody->DestroyComponent();
	}
	M_PhysicsBody = nullptr;
	for (const auto& [Part, Enabled] : M_SuspendedCollision)
	{
		if (Part.IsValid())
		{
			Part->SetCollisionEnabled(Enabled);
		}
	}
	M_SuspendedCollision.Reset();
}

void UWreckAirFallComponent::TickFalling(const float DeltaTime)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const FVector OldCentre = M_State.Centre;
	FWreckAirFallMath::StepFall(M_State, DeltaTime, World->GetGravityZ());
	UpdateGroundOrStay(OldCentre);
	if (FWreckAirFallMath::GetIsTouchingGround(M_State, M_Body.Extent, M_Ground)
		|| M_State.ElapsedSeconds >= WreckAirFallConstants::MaxFallSeconds)
	{
		StartSettling();
	}
	ApplyPose();
}

void UWreckAirFallComponent::StartSettling()
{
	using namespace WreckAirFallConstants;
	M_ContactRotation = M_State.Rotation;
	const FQuat RestRotation = FWreckAirFallMath::GetRestRotation(M_ContactRotation, M_Ground.Normal);
	const float ToppleDegrees = FMath::RadiansToDegrees(
		static_cast<float>(M_ContactRotation.AngularDistance(RestRotation)));
	M_SettleSeconds = FMath::Clamp(ToppleDegrees / ToppleDegreesPerSecond, MinSettleSeconds, MaxSettleSeconds);
	M_SettleElapsed = 0.f;
	FWreckAirFallMath::PlaceOnGround(M_State, M_Body.Extent, M_Ground, RestSinkCm);
	if (not bM_HasPlayedLanding && FMath::Abs(M_State.Velocity.Z) >= MinThudSpeed)
	{
		bM_HasPlayedLanding = true;
		PlayLanding();
	}
	M_Phase = EWreckAirFallPhase::Settling;
}

void UWreckAirFallComponent::TickSettling(const float DeltaTime)
{
	using namespace WreckAirFallConstants;
	M_SettleElapsed += DeltaTime;
	const float SpeedLeft = 1.f - FMath::Clamp(M_SettleElapsed / M_SettleSeconds, 0.f, 1.f);
	const FVector OldCentre = M_State.Centre;
	M_State.Centre += FVector(M_State.Velocity.X, M_State.Velocity.Y, 0.0) * (SkidSpeedShare * SpeedLeft * DeltaTime);
	UpdateGroundOrStay(OldCentre);
	const float Alpha = FWreckAirFallMath::GetSettleAlpha(M_SettleElapsed, M_SettleSeconds);
	M_State.Rotation = FQuat::Slerp(M_ContactRotation,
	                                FWreckAirFallMath::GetRestRotation(M_ContactRotation, M_Ground.Normal), Alpha);
	FWreckAirFallMath::PlaceOnGround(M_State, M_Body.Extent, M_Ground, RestSinkCm);
	ApplyPose();
	if (Alpha >= 1.f)
	{
		FinishLanding();
	}
}

void UWreckAirFallComponent::FinishLanding()
{
	M_Phase = EWreckAirFallPhase::Done;
	RestoreGroundUse();
	// The clients are told the final place, whatever the age of the wreck.
	FRTSNetRuntimeActorNotes::NoteLookChanged(GetOwner());
	UE_LOG(LogWreckAirFall, Log, TEXT("RTS_WAF landed wreck=%s seconds=%.2f location=%s ground_z=%.0f"),
	       *GetNameSafe(GetOwner()), M_State.ElapsedSeconds + M_SettleElapsed,
	       *GetOwner()->GetActorLocation().ToCompactString(), M_Ground.Point.Z);
}

void UWreckAirFallComponent::TickFollowing(const float DeltaTime)
{
	using namespace WreckAirFallConstants;
	M_FollowSecondsLeft -= DeltaTime;
	if (M_FollowSecondsLeft <= 0.f)
	{
		M_Phase = EWreckAirFallPhase::Done;
		return;
	}
	const FTransform WreckTransform = WreckAirFallHelpers::GetUnscaledTransform(*GetOwner());
	M_State.Rotation = WreckTransform.GetRotation();
	M_State.Centre = WreckTransform.TransformPosition(M_Body.LocalCentre);
	if (bM_HasPlayedLanding || not FindGround(M_State.Centre, M_Ground))
	{
		return;
	}
	const double Height = M_State.Centre.Z - M_Ground.Point.Z
		- FWreckAirFallMath::GetReach(M_Body.Extent, M_State.Rotation, FVector::UpVector);
	bM_WasSeenInAir = bM_WasSeenInAir || Height > CopyInAirHeight;
	FWreckAirFallState Lowered = M_State;
	Lowered.Centre.Z -= CopyLandedTolerance;
	if (not bM_WasSeenInAir || not FWreckAirFallMath::GetIsTouchingGround(Lowered, M_Body.Extent, M_Ground))
	{
		return;
	}
	bM_HasPlayedLanding = true;
	M_FollowSecondsLeft = FMath::Min(M_FollowSecondsLeft, FollowSecondsAfterLanding);
	PlayLanding();
}

void UWreckAirFallComponent::PlayLanding() const
{
	UWreckPartFlightComponent::SpawnWreckExplosion(this, WreckAirFallConstants::LandingExplosionType, M_Ground.Point,
	                                               nullptr);
}

void UWreckAirFallComponent::ApplyPose() const
{
	GetOwner()->SetActorLocationAndRotation(FWreckAirFallMath::GetActorLocation(M_State, M_Body), M_State.Rotation, false,
	                                        nullptr, ETeleportType::TeleportPhysics);
}

void UWreckAirFallComponent::UpdateGroundOrStay(const FVector& OldCentre)
{
	const FVector SearchFrom(M_State.Centre.X, M_State.Centre.Y, FMath::Max(OldCentre.Z, M_State.Centre.Z));
	if (FindGround(SearchFrom, M_Ground))
	{
		return;
	}
	// Past the edge of the map: straight down from here, onto the ground found last.
	M_State.Centre.X = OldCentre.X;
	M_State.Centre.Y = OldCentre.Y;
	M_State.Velocity.X = 0.0;
	M_State.Velocity.Y = 0.0;
}

bool UWreckAirFallComponent::FindGround(const FVector& Location, FWreckAirFallGround& OutGround) const
{
	using namespace WreckAirFallConstants;
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector Start = Location + FVector::UpVector * GroundTraceUp;
	const FVector End = Location - FVector::UpVector * GroundTraceDown;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WreckAirFallGround), false, GetOwner());
	for (int32 TraceIndex = 0; TraceIndex <= MaxSkippedMovableHits; ++TraceIndex)
	{
		FHitResult Hit;
		if (not World->LineTraceSingleByChannel(Hit, Start, End, COLLISION_TRACE_LANDSCAPE, QueryParams))
		{
			return false;
		}
		const UPrimitiveComponent* const HitComponent = Hit.GetComponent();
		if (IsValid(HitComponent) && HitComponent->Mobility != EComponentMobility::Movable)
		{
			OutGround.Point = Hit.ImpactPoint;
			OutGround.Normal = Hit.ImpactNormal;
			return true;
		}
		QueryParams.AddIgnoredActor(Hit.GetActor());
	}
	return false;
}

void UWreckAirFallComponent::SuspendGroundUse()
{
	AActor* const Wreck = GetOwner();
	const TInlineComponentArray<UNavRelevantComponent*> NavigationComponents(Wreck);
	for (UNavRelevantComponent* const NavigationComponent : NavigationComponents)
	{
		if (IsValid(NavigationComponent) && NavigationComponent->IsNavigationRelevant())
		{
			NavigationComponent->SetNavigationRelevancy(false);
			M_SuspendedNavigation.Add(NavigationComponent);
		}
	}
	AScavengeableObject* const Scavengeable = Cast<AScavengeableObject>(Wreck);
	bM_RestoreScavenging = IsValid(Scavengeable) && Scavengeable->GetCanScavenge();
	if (bM_RestoreScavenging)
	{
		Scavengeable->SetIsScavengeEnabled(false);
	}
}

void UWreckAirFallComponent::RestoreGroundUse()
{
	for (const TWeakObjectPtr<UNavRelevantComponent>& NavigationComponent : M_SuspendedNavigation)
	{
		if (NavigationComponent.IsValid())
		{
			// Before it registers again: the cached bounds are still those in the air.
			NavigationComponent->UpdateNavigationBounds();
			NavigationComponent->SetNavigationRelevancy(true);
		}
	}
	M_SuspendedNavigation.Reset();
	AScavengeableObject* const Scavengeable = Cast<AScavengeableObject>(GetOwner());
	if (bM_RestoreScavenging && IsValid(Scavengeable))
	{
		Scavengeable->SetIsScavengeEnabled(true);
	}
}

void UWreckAirFallComponent::CollectCharMaterials()
{
	const FTransform WreckTransform = WreckAirFallHelpers::GetUnscaledTransform(*GetOwner());
	const TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (const UStaticMeshComponent* const Mesh : Meshes)
	{
		UMaterialInstanceDynamic* const Overlay = IsValid(Mesh)
			                                          ? Cast<UMaterialInstanceDynamic>(Mesh->GetOverlayMaterial())
			                                          : nullptr;
		FLinearColor Centre;
		if (not IsValid(Overlay) || M_CharMaterials.Contains(Overlay)
			|| not Overlay->GetVectorParameterValue(FHashedMaterialParameterInfo(WreckAirFallConstants::CharCentreParam), Centre))
		{
			continue;
		}
		M_CharMaterials.Add(Overlay);
		M_CharLocalCentres.Add(WreckTransform.InverseTransformPosition(FVector(Centre.R, Centre.G, Centre.B)));
	}
}

void UWreckAirFallComponent::MoveCharMaterials() const
{
	const FTransform WreckTransform = WreckAirFallHelpers::GetUnscaledTransform(*GetOwner());
	for (int32 Index = 0; Index < M_CharMaterials.Num(); ++Index)
	{
		if (not IsValid(M_CharMaterials[Index]))
		{
			continue;
		}
		const FVector Centre = WreckTransform.TransformPosition(M_CharLocalCentres[Index]);
		M_CharMaterials[Index]->SetVectorParameterValue(WreckAirFallConstants::CharCentreParam,
		                                                FLinearColor(Centre.X, Centre.Y, Centre.Z));
	}
}
