// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrackSuspensionComponent.h"

#include "AsyncTickFunctions.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackPhysicsMovementComp/TrackPhysicsMovement.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TrackRunningGearData.h"
#include "TrackSuspensionSubsystem.h"

namespace TrackSuspensionPrivate
{
	constexpr float RayStartHeight = 150.f;
	constexpr float RayDepth = 150.f;
	// How fast a parked hull that is pushed loses its speed again (1/s), up to what its grip on the ground can do.
	constexpr float ParkedBrakeRate = 20.f;
	// A vehicle that rolls out after its order brakes with its drive; below this speed (cm/s) its tracks hold it.
	constexpr float FastestHeldSpeed = 100.f;
	// Mean distance of the contact with the ground from the middle of the hull, for the grip against turning.
	constexpr float ParkedYawArm = 150.f;
	// A spot another wheel looked up counts when it is this near, as a part of the distance between two rays: spots lie
	// one ray distance apart, so half of it and a bit always finds one on a straight drive.
	constexpr float RememberedDistanceScale = 0.6f;
	// How fast the hull of a guest leans over to the ground (1/s); about as fast as the springs do it on the host.
	constexpr float LeanRate = 10.f;
	// A hull that moves further than this in one frame was put somewhere else and takes the lean of that place at once.
	constexpr float PlacedElsewhereDistance = 500.f;
	constexpr float SmallestLeanChange = 0.02f;

	// ---- Ground outside the landscape channel
	// Springs that carry less than this part of the weight for this long, on a hull that does not fall.
	constexpr float SmallestGoodShare = 0.75f;
	constexpr float BadlyCarriedSeconds = 0.3f;
	constexpr float SlowestFall = 60.f;
	constexpr float SolidGroundSearchSeconds = 3.f;
	// Low enough to miss what stands beside the wheel and would not hold it.
	constexpr float SolidRayStartHeight = 45.f;

	int32 CountBodies(const USkeletalMeshComponent& Mesh)
	{
		int32 NumBodies = 0;
		for (const FBodyInstance* const Body : Mesh.Bodies)
		{
			NumBodies += Body && Body->IsValidBodyInstance() ? 1 : 0;
		}
		return NumBodies;
	}
}

UTrackSuspensionComponent::UTrackSuspensionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTrackSuspensionComponent::InitTrackSuspension(
	USkeletalMeshComponent* ChassisMesh,
	UTrackPhysicsMovement* Movement)
{
	UWorld* const World = GetWorld();
	if (not IsValid(ChassisMesh) || not IsValid(Movement) || not IsValid(World))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "ChassisMesh or Movement", "InitTrackSuspension", GetOwner());
		return;
	}
	if (bM_IsStarted.Load() || not ReadRunningGear(*ChassisMesh))
	{
		return;
	}
	M_ChassisMesh = ChassisMesh;
	M_Movement = Movement;
	M_Subsystem = World->GetSubsystem<UTrackSuspensionSubsystem>();
	if (not IsValid(M_Subsystem))
	{
		return;
	}
	M_Samples.SetNum(M_AxleLocations.Num());
	// Old enough to be looked up in the first step.
	M_SampleSeconds.Init(-MAX_flt, M_AxleLocations.Num());
	M_SharedSamples.SetNum(M_AxleLocations.Num());
	bM_IsStarted.Store(true);
	M_Subsystem->RegisterSuspension(this);
	Movement->SetTrackSuspension(this);
	StopPartsFromPushingHull(*ChassisMesh);
	InitMeasuringAlongGround();
}

void UTrackSuspensionComponent::StopPartsFromPushingHull(const USkeletalMeshComponent& ChassisMesh) const
{
	TInlineComponentArray<UPrimitiveComponent*> Parts;
	GetOwner()->GetComponents(Parts, true);
	for (UPrimitiveComponent* const Part : Parts)
	{
		if (not IsValid(Part) || Part == &ChassisMesh || not Part->IsAttachedTo(&ChassisMesh))
		{
			continue;
		}
		const FBodyInstance* const Body = Part->GetBodyInstance(NAME_None, false);
		const bool bIsWeldedToHull = Body && Body->WeldParent;
		if (Part->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && not bIsWeldedToHull
			&& not Part->IsSimulatingPhysics())
		{
			Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		}
	}
}

void UTrackSuspensionComponent::InitMeasuringAlongGround()
{
	APawn* const Pawn = Cast<APawn>(GetOwner());
	if (not IsValid(Pawn))
	{
		return;
	}
	Pawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &UTrackSuspensionComponent::OnControllerChanged);
	OnControllerChanged(Pawn, nullptr, Pawn->GetController());
}

void UTrackSuspensionComponent::OnControllerChanged(
	APawn* Pawn,
	AController* OldController,
	AController* NewController)
{
	const AAITankMaster* const TankController = Cast<AAITankMaster>(NewController);
	UTrackPathFollowingComponent* const PathFollowing = IsValid(TankController)
		? Cast<UTrackPathFollowingComponent>(TankController->GetPathFollowingComponent())
		: nullptr;
	if (IsValid(PathFollowing))
	{
		PathFollowing->SetMeasuresAlongGround(M_PathPointHeightTolerance);
	}
}

bool UTrackSuspensionComponent::ReadRunningGear(const USkeletalMeshComponent& ChassisMesh)
{
	const UTrackRunningGearData* const RunningGear =
		UTrackRunningGearData::FindOn(ChassisMesh.GetSkeletalMeshAsset());
	if (not RunningGear || not RunningGear->Layout.GetIsValid())
	{
		RTSFunctionLibrary::ReportError("The chassis mesh has no usable running gear data."
			"\n Mesh: " + GetNameSafe(ChassisMesh.GetSkeletalMeshAsset()) +
			"\n See UTrackSuspensionComponent::ReadRunningGear");
		return false;
	}
	M_Layout = RunningGear->Layout.GetScaled(ChassisMesh.GetComponentScale().X);
	M_Tuning = RunningGear->Tuning;
	ReadSolidGround(ChassisMesh);
	return ReadAxleLocations(ChassisMesh);
}

void UTrackSuspensionComponent::ReadSolidGround(const USkeletalMeshComponent& ChassisMesh)
{
	M_HullChannel = ChassisMesh.GetCollisionObjectType();
	M_SolidGroundResponses = ChassisMesh.GetCollisionResponseToChannels();
	for (const ECollisionChannel UnitChannel : {COLLISION_OBJ_PLAYER, COLLISION_OBJ_ENEMY, COLLISION_OBJ_ENEMY_HULL,
		ECC_Pawn, ECC_PhysicsBody, ECC_Vehicle, ECC_Destructible})
	{
		M_SolidGroundResponses.SetResponse(UnitChannel, ECR_Ignore);
	}
}

bool UTrackSuspensionComponent::ReadAxleLocations(const USkeletalMeshComponent& ChassisMesh)
{
	const USkeletalMesh* const SkeletalMesh = ChassisMesh.GetSkeletalMeshAsset();
	const FBodyInstance* const HullBody = ChassisMesh.GetBodyInstance();
	const UBodySetup* const HullSetup = HullBody ? HullBody->GetBodySetup() : nullptr;
	if (not IsValid(HullSetup))
	{
		RTSFunctionLibrary::ReportError("The chassis mesh has no hull body."
			"\n Mesh: " + GetNameSafe(SkeletalMesh) + "\n See UTrackSuspensionComponent::ReadAxleLocations");
		return false;
	}
	M_HullBody = FTransform(SkeletalMesh->GetComposedRefPoseMatrix(HullSetup->BoneName));
	// Some skeletons have a scaled root bone; the physics body that goes with it is never scaled.
	M_HullBody.RemoveScaling();
	M_AxleLocations.Reset();
	for (const bool bIsLeft : {true, false})
	{
		for (int32 AxleIndex = 0; AxleIndex < M_Layout.GetNumGroundAxles(); ++AxleIndex)
		{
			const FTrackAxle& LayoutAxle = M_Layout.Axles[AxleIndex];
			const FName BoneName = bIsLeft ? LayoutAxle.LeftBone : LayoutAxle.RightBone;
			if (SkeletalMesh->GetRefSkeleton().FindBoneIndex(BoneName) == INDEX_NONE)
			{
				RTSFunctionLibrary::ReportError("The chassis mesh has no axle bone " + BoneName.ToString() +
					"\n Mesh: " + SkeletalMesh->GetName() + "\n See UTrackSuspensionComponent::ReadAxleLocations");
				return false;
			}
			const FTransform Axle(SkeletalMesh->GetComposedRefPoseMatrix(BoneName));
			M_AxleLocations.Add(
				M_HullBody.InverseTransformPosition(Axle.GetLocation()) * ChassisMesh.GetComponentScale());
		}
	}
	return M_AxleLocations.Num() <= FTrackSuspensionSolver::MaxPoints;
}

void UTrackSuspensionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(M_Movement))
	{
		M_Movement->SetTrackSuspension(nullptr);
	}
	if (IsValid(M_Subsystem))
	{
		M_Subsystem->UnregisterSuspension(this);
	}
	bM_IsStarted.Store(false);
	Super::EndPlay(EndPlayReason);
}

void UTrackSuspensionComponent::CopyGroundSamples(TArray<FTrackGroundSample>& OutSamples) const
{
	FScopeLock ScopeLock(&M_SharedSamplesLock);
	OutSamples = M_SharedSamples;
}

void UTrackSuspensionComponent::UpdatePhysicsBlending(const bool bLeavesOutBlending) const
{
	if (not IsValid(M_ChassisMesh))
	{
		return;
	}
	const FBodyInstance* const Hull = M_ChassisMesh->GetBodyInstance();
	if (Hull == nullptr || TrackSuspensionPrivate::CountBodies(*M_ChassisMesh) != 1 || not M_ChassisMesh->IsSimulatingPhysics())
	{
		return;
	}
	// The engine stops moving the mesh along with a sleeping hull that is not blended in, and may miss that it wakes up.
	const float BlendWeight = bLeavesOutBlending && M_ChassisMesh->RigidBodyIsAwake() ? 0.f : 1.f;
	if (Hull->PhysicsBlendWeight != BlendWeight)
	{
		M_ChassisMesh->SetAllBodiesPhysicsBlendWeight(BlendWeight);
	}
}

bool UTrackSuspensionComponent::TryGetGroundNormal(FVector& OutGroundNormal) const
{
	if (not bM_CarriesHull || not M_Result.bHasGroundPlane)
	{
		return false;
	}
	OutGroundNormal = M_Result.GroundNormal;
	return true;
}

FVector UTrackSuspensionComponent::GetDriveForceOffset() const
{
	return M_Result.GroundNormal * (-M_Result.CentreOfMassHeight * M_Tuning.DriveHeightFactor);
}

bool UTrackSuspensionComponent::GetMustCarryHull(const Chaos::FRigidBodyHandle_Internal& RigidBody) const
{
	const Chaos::EObjectStateType ObjectState = RigidBody.ObjectState();
	if (ObjectState == Chaos::EObjectStateType::Dynamic)
	{
		return true;
	}
	// Dug in or driven by a host the hull is kinematic; a parked hull that fell asleep stays where it is.
	return ObjectState == Chaos::EObjectStateType::Sleeping && not M_Movement->GetIsParked();
}

void UTrackSuspensionComponent::Solve_AnyThread(const float DeltaTime)
{
	bM_HasFreshResult = true;
	bM_CarriesHull = false;
	if (bM_IsPlacedByHost)
	{
		return;
	}
	const Chaos::FRigidBodyHandle_Internal* const RigidBody =
		UAsyncTickFunctions::GetInternalHandle(M_ChassisMesh, NAME_None);
	if (not RigidBody || not GetMustCarryHull(*RigidBody))
	{
		return;
	}
	InitSolver(RigidBody->CenterOfMass());
	FTrackHullState Hull;
	Hull.Location = RigidBody->X();
	Hull.Rotation = RigidBody->R();
	Hull.CentreOfMass = Hull.Location + Hull.Rotation.RotateVector(RigidBody->CenterOfMass());
	Hull.LinearVelocity = RigidBody->V();
	Hull.AngularVelocity = RigidBody->W();
	if (RefreshGroundSamples(Hull, DeltaTime))
	{
		ShareGroundSamples();
	}
	M_Result = M_Solver.Solve(Hull, M_Samples);
	M_CarriedShare.Store(M_Result.ForcePerMass.Z / FTrackSuspensionSolver::GravityAcceleration);
	bM_CarriesHull = true;
	UpdateSolidGroundSearch(Hull, DeltaTime);
}

void UTrackSuspensionComponent::UpdateSolidGroundSearch(const FTrackHullState& Hull, const float DeltaTime)
{
	using namespace TrackSuspensionPrivate;
	const bool bIsBadlyCarried = M_CarriedShare.Load() < SmallestGoodShare &&
		FMath::Abs(Hull.LinearVelocity.Z) < SlowestFall;
	M_BadlyCarriedSeconds = bIsBadlyCarried ? M_BadlyCarriedSeconds + DeltaTime : 0.f;
	if (M_BadlyCarriedSeconds > BadlyCarriedSeconds)
	{
		if (not bM_LooksForSolidGround)
		{
			// The spots found so far lie under the floor.
			M_SampleSeconds.Init(-MAX_flt, M_SampleSeconds.Num());
			M_LeftGroundMemory.Reset();
			M_RightGroundMemory.Reset();
		}
		bM_LooksForSolidGround = true;
		M_BadlyCarriedSeconds = 0.f;
		M_StopLookingSeconds = M_SolvedSeconds + SolidGroundSearchSeconds;
	}
	if (bM_LooksForSolidGround && M_SolvedSeconds > M_StopLookingSeconds)
	{
		// Goes on as long as a wheel stands on such a floor; TraceGround moves the end up then.
		bM_LooksForSolidGround = false;
	}
}

void UTrackSuspensionComponent::InitSolver(const FVector& CentreOfMass)
{
	if (bM_IsSolverReady)
	{
		return;
	}
	M_Solver.Init(M_Layout, M_Tuning, M_AxleLocations, CentreOfMass);
	bM_IsSolverReady = true;
}

void UTrackSuspensionComponent::ShareGroundSamples()
{
	FScopeLock ScopeLock(&M_SharedSamplesLock);
	M_SharedSamples = M_Samples;
}

bool UTrackSuspensionComponent::GetIsPlacedByHostNow() const
{
	const AActor* const Owner = GetOwner();
	return IsValid(M_ChassisMesh) && not M_ChassisMesh->IsSimulatingPhysics() &&
		IsValid(Owner) && Owner->GetAttachParentActor() == nullptr;
}

void UTrackSuspensionComponent::SetIsPlacedByHost(const bool bIsPlacedByHost)
{
	bM_IsPlacedByHost = bIsPlacedByHost;
	bM_HasLean = false;
	if (not bIsPlacedByHost)
	{
		// Carried away: the wheels hang at rest instead of following the ground it left.
		M_Samples.Init(FTrackGroundSample(), M_Samples.Num());
		M_SampleSeconds.Init(-MAX_flt, M_SampleSeconds.Num());
		ShareGroundSamples();
	}
}

void UTrackSuspensionComponent::ReadPlacedHull()
{
	const FBodyInstance* const Body = M_ChassisMesh->GetBodyInstance();
	InitSolver(Body ? Body->GetMassSpaceLocal().GetLocation() : FVector::ZeroVector);
	const FTransform& MeshTransform = M_ChassisMesh->GetComponentTransform();
	const FVector Location = MeshTransform.TransformPosition(M_HullBody.GetLocation());
	const bool bIsElsewhere = FVector::DistSquared(Location, M_PlacedHull.Location) >
		FMath::Square(TrackSuspensionPrivate::PlacedElsewhereDistance);
	bM_HasLean = bM_HasLean && not bIsElsewhere;
	M_PlacedHull.Location = Location;
	M_PlacedHull.Rotation = MeshTransform.GetRotation() * M_HullBody.GetRotation();
}

void UTrackSuspensionComponent::RefreshGroundOfPlacedHull_AnyThread(const float DeltaTime)
{
	if (RefreshGroundSamples(M_PlacedHull, DeltaTime))
	{
		ShareGroundSamples();
	}
}

void UTrackSuspensionComponent::LeanPlacedHull(const float DeltaTime)
{
	FVector GroundNormal;
	if (not M_Solver.TryGetGroundPlane(M_PlacedHull, M_Samples, bM_HasLean, GroundNormal))
	{
		return;
	}
	const float Alpha = bM_HasLean ? 1.f - FMath::Exp(-TrackSuspensionPrivate::LeanRate * DeltaTime) : 1.f;
	M_LeanNormal = FMath::Lerp(M_LeanNormal, GroundNormal, Alpha).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	bM_HasLean = true;
	AActor* const Owner = GetOwner();
	const FRotator OldRotation = Owner->GetActorRotation();
	// Forward along the ground, straight above the heading of the host.
	FVector Forward = FRotator(0.f, OldRotation.Yaw, 0.f).Vector();
	Forward.Z = -FVector::DotProduct(Forward, M_LeanNormal) / M_LeanNormal.Z;
	const FRotator NewRotation = FRotationMatrix::MakeFromXZ(Forward, M_LeanNormal).Rotator();
	if (not NewRotation.Equals(OldRotation, TrackSuspensionPrivate::SmallestLeanChange))
	{
		Owner->SetActorRotation(NewRotation, ETeleportType::None);
	}
}

bool UTrackSuspensionComponent::RefreshGroundSamples(const FTrackHullState& Hull, const float DeltaTime)
{
	M_SolvedSeconds += DeltaTime;
	const double OldestSeconds = M_SolvedSeconds - M_Tuning.RetraceSeconds;
	bool bHasNewSample = false;
	for (int32 PointIndex = 0; PointIndex < M_Samples.Num(); ++PointIndex)
	{
		const FVector ContactPoint = Hull.Location +
			Hull.Rotation.RotateVector(M_Solver.GetContactPoint(PointIndex));
		const bool bIsSampleGood = M_SampleSeconds[PointIndex] > OldestSeconds &&
			FVector::DistSquaredXY(M_Samples[PointIndex].Point, ContactPoint) < FMath::Square(M_Tuning.RetraceDistance);
		if (bIsSampleGood)
		{
			continue;
		}
		RefreshGroundSample(PointIndex, ContactPoint, OldestSeconds);
		bHasNewSample = true;
	}
	return bHasNewSample;
}

void UTrackSuspensionComponent::RefreshGroundSample(
	const int32 PointIndex,
	const FVector& ContactPoint,
	const double OldestSeconds)
{
	FTrackGroundMemory& Memory = PointIndex < M_Layout.GetNumGroundAxles() ? M_LeftGroundMemory : M_RightGroundMemory;
	const float NearbyDistance = M_Tuning.RetraceDistance * TrackSuspensionPrivate::RememberedDistanceScale;
	if (const FTrackGroundSample* const Remembered =
		Memory.FindNear(ContactPoint, NearbyDistance, OldestSeconds, M_SampleSeconds[PointIndex]))
	{
		M_Samples[PointIndex] = *Remembered;
		return;
	}
	M_Samples[PointIndex] = TraceGround(ContactPoint);
	M_SampleSeconds[PointIndex] = M_SolvedSeconds;
	Memory.Remember(M_Samples[PointIndex], M_SolvedSeconds);
}

FTrackGroundSample UTrackSuspensionComponent::TraceGround(const FVector& ContactPoint)
{
	FTrackGroundSample Sample;
	// Without ground this still tells where the ray went, so the next one waits until the wheel has moved on.
	Sample.Point = ContactPoint;
	const UWorld* const World = GetWorld();
	if (not World)
	{
		return Sample;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TrackSuspension), false, GetOwner());
	FHitResult Hit;
	Sample.bHasGround = World->LineTraceSingleByChannel(
		Hit,
		ContactPoint + FVector(0.f, 0.f, TrackSuspensionPrivate::RayStartHeight),
		ContactPoint - FVector(0.f, 0.f, TrackSuspensionPrivate::RayDepth),
		COLLISION_TRACE_LANDSCAPE,
		Params);
	if (Sample.bHasGround)
	{
		Sample.Point = Hit.ImpactPoint;
		Sample.Normal = Hit.ImpactNormal;
	}
	if (not bM_LooksForSolidGround)
	{
		return Sample;
	}
	const bool bHasSolidGround = World->LineTraceSingleByChannel(
		Hit,
		ContactPoint + FVector(0.f, 0.f, TrackSuspensionPrivate::SolidRayStartHeight),
		ContactPoint - FVector(0.f, 0.f, TrackSuspensionPrivate::RayDepth),
		M_HullChannel,
		Params,
		FCollisionResponseParams(M_SolidGroundResponses));
	if (bHasSolidGround && not Hit.bStartPenetrating &&
		(not Sample.bHasGround || Hit.ImpactPoint.Z > Sample.Point.Z + UE_KINDA_SMALL_NUMBER))
	{
		Sample.bHasGround = true;
		Sample.Point = Hit.ImpactPoint;
		Sample.Normal = Hit.ImpactNormal;
		M_StopLookingSeconds = M_SolvedSeconds + TrackSuspensionPrivate::SolidGroundSearchSeconds;
	}
	return Sample;
}

void UTrackSuspensionComponent::AsyncTick(const float DeltaTime)
{
	Super::AsyncTick(DeltaTime);
	if (not bM_IsStarted.Load())
	{
		return;
	}
	if (not bM_HasFreshResult)
	{
		M_Subsystem->SolveAll_PhysicsThread(DeltaTime);
	}
	bM_HasFreshResult = false;
	if (bM_CarriesHull && M_RightingSecondsLeft.Load() > 0.f)
	{
		if (const Chaos::FRigidBodyHandle_Internal* const Tipped = UAsyncTickFunctions::GetInternalHandle(M_ChassisMesh, NAME_None))
		{
			RightHull(*Tipped, DeltaTime);
		}
	}
	if (not bM_CarriesHull || M_Result.NumLoadedWheels == 0)
	{
		return;
	}
	Chaos::FRigidBodyHandle_Internal* const RigidBody =
		UAsyncTickFunctions::GetInternalHandle(M_ChassisMesh, NAME_None);
	if (not RigidBody)
	{
		return;
	}
	const float Mass = RigidBody->M();
	// Not marked as a change from outside: the hull must be able to fall asleep on its springs.
	RigidBody->AddForce(M_Result.ForcePerMass * Mass, false);
	RigidBody->AddTorque(M_Result.TorquePerMass * Mass, false);
	// Also while another vehicle leans on it: a shoved vehicle braces itself and does not count as parked then.
	const bool bIsStandingOrShoved = M_Movement->GetIsWithoutOrder() &&
		RigidBody->V().SizeSquared() < FMath::Square(TrackSuspensionPrivate::FastestHeldSpeed);
	if (M_Result.bHasGroundPlane && (M_Movement->GetIsParked() || bIsStandingOrShoved))
	{
		HoldParkedHull(*RigidBody);
	}
}

bool UTrackSuspensionComponent::TryStartRighting()
{
	if (not bM_IsStarted.Load() || bM_IsPlacedByHost || not IsValid(M_ChassisMesh) || not M_ChassisMesh->IsSimulatingPhysics())
	{
		return false;
	}
	// Shorter than the time between two checks of the vehicle, which sets it upright when this did not work.
	constexpr float LongestRightingSeconds = 1.9f;
	M_RightingSecondsLeft.Store(LongestRightingSeconds);
	M_ChassisMesh->WakeAllRigidBodies();
	return true;
}

void UTrackSuspensionComponent::RightHull(const Chaos::FRigidBodyHandle_Internal& RigidBody, const float DeltaTime)
{
	constexpr float RateGain = 3.f;
	constexpr float FastestRate = 1.9f;
	constexpr float RateGrowth = 5.f;
	// Less than the springs can finish by themselves, also on a slope.
	constexpr float SmallestTilt = 0.35f;
	const FQuat Rotation = RigidBody.R();
	const FVector Up = Rotation.GetUpVector();
	const float Tilt = FMath::Acos(FMath::Clamp(static_cast<float>(Up.Z), -1.f, 1.f));
	const float SecondsLeft = Tilt < SmallestTilt ? 0.f : M_RightingSecondsLeft.Load() - DeltaTime;
	M_RightingSecondsLeft.Store(FMath::Max(SecondsLeft, 0.f));
	if (SecondsLeft <= 0.f)
	{
		M_RightingRate = 0.f;
		return;
	}
	M_RightingRate = FMath::Min3(M_RightingRate + RateGrowth * DeltaTime, FastestRate, Tilt * RateGain);
	// Flat on its roof every way back is as short: over the side.
	const FVector Axis = FVector::CrossProduct(Up, FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, Rotation.GetForwardVector());
	UAsyncTickFunctions::ATP_SetAngularVelocityInRadians(M_ChassisMesh, Axis * M_RightingRate, false, NAME_None);
}

void UTrackSuspensionComponent::HoldParkedHull(Chaos::FRigidBodyHandle_Internal& RigidBody) const
{
	const FVector& Normal = M_Result.GroundNormal;
	const float Grip = M_Tuning.ParkedFriction * M_Result.ForcePerMass.Size();
	const FVector GravityAlongGround = FVector::VectorPlaneProject(
		FVector(0.f, 0.f, -FTrackSuspensionSolver::GravityAcceleration), Normal);
	const FVector Brake = FVector::VectorPlaneProject(RigidBody.V(), Normal) *
		TrackSuspensionPrivate::ParkedBrakeRate;
	const FVector Hold = (-GravityAlongGround - Brake).GetClampedToMaxSize(Grip);
	RigidBody.AddForce(Hold * RigidBody.M(), false);

	const FVector Up = FQuat(RigidBody.R()).GetUpVector();
	const Chaos::FMatrix33 WorldInertia = Chaos::FParticleUtilitiesXR::GetWorldInertia(&RigidBody);
	const double YawInertia = FVector::DotProduct(Up, WorldInertia * Up);
	const double LargestTorque = Grip * RigidBody.M() * TrackSuspensionPrivate::ParkedYawArm;
	const double YawBrake = FVector::DotProduct(RigidBody.W(), Up) * TrackSuspensionPrivate::ParkedBrakeRate * YawInertia;
	RigidBody.AddTorque(Up * -FMath::Clamp(YawBrake, -LargestTorque, LargestTorque), false);
}
