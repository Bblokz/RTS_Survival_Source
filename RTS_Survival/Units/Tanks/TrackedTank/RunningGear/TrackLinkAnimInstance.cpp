// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrackLinkAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TrackRunningGearData.h"
#include "TrackSuspensionComponent.h"

namespace TrackLinkAnimPrivate
{
	// A vehicle that moves further than this in one frame was put somewhere else; its tracks do not spin up for that.
	constexpr float TeleportDistance = 500.f;
	// How fast a wheel goes to where the ground wants it (1/s); hides the steps between two ground samples.
	constexpr float WheelFollowRate = 22.f;
	// Below these nothing on the tracks changes that could be seen, and the last pose is used again.
	constexpr float SettledLocationTolerance = 0.02f;
	constexpr float SettledRotationTolerance = 0.00001f;
	constexpr float SettledWheelTolerance = 0.05f;
	constexpr float SettledSteerTolerance = 0.005f;
	constexpr float LargestSteerAngle = 0.55f;
	// How fast the front wheels of a half-track turn to where they should point (1/s).
	constexpr float SteerRate = 7.f;
	// Moves smaller than these in one frame say nothing about where a vehicle steers.
	constexpr float SmallestSteeredDistance = 0.05f;
	constexpr float SmallestSteeredYaw = 0.0002f;

	int32 FindNumberedBone(const FReferenceSkeleton& Skeleton, const FName Prefix, const int32 Number)
	{
		return Skeleton.FindBoneIndex(FName(*FString::Printf(TEXT("%s%d"), *Prefix.ToString(), Number)));
	}

	FTransform GetParentInverse(const USkeletalMesh& SkeletalMesh, const int32 BoneIndex)
	{
		const int32 ParentIndex = SkeletalMesh.GetRefSkeleton().GetParentIndex(BoneIndex);
		return ParentIndex == INDEX_NONE
			? FTransform::Identity
			: FTransform(SkeletalMesh.GetComposedRefPoseMatrix(ParentIndex)).Inverse();
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Proxy

void FTrackLinkAnimProxy::InitRunningGear(const USkeletalMesh& SkeletalMesh, const FTrackRunningGearLayout& Layout)
{
	M_Layout = Layout;
	bM_HasAnimGraph = GetRootNode() != nullptr;
	bM_HasPose = false;
	bM_IsSettled = false;
	M_SteerAngle = 0.f;
	for (int32 SideIndex = 0; SideIndex < NumSides; ++SideIndex)
	{
		InitSide(SkeletalMesh, SideIndex);
	}
	InitSteering();
}

void FTrackLinkAnimProxy::InitSide(const USkeletalMesh& SkeletalMesh, const int32 SideIndex)
{
	using namespace TrackLinkAnimPrivate;
	FTrackSideGear& Side = M_Sides[SideIndex];
	Side = FTrackSideGear();
	const bool bIsLeft = SideIndex == 0;
	const FName LinkPrefix = bIsLeft ? M_Layout.LeftLinkPrefix : M_Layout.RightLinkPrefix;
	const FReferenceSkeleton& RefSkeleton = SkeletalMesh.GetRefSkeleton();
	for (const FTrackAxle& Axle : M_Layout.Axles)
	{
		const int32 BoneIndex = RefSkeleton.FindBoneIndex(bIsLeft ? Axle.LeftBone : Axle.RightBone);
		if (BoneIndex == INDEX_NONE)
		{
			Side = FTrackSideGear();
			return;
		}
		Side.AxleBones.Add(BoneIndex);
		Side.AxleRestPoses.Add(FTransform(SkeletalMesh.GetComposedRefPoseMatrix(BoneIndex)));
		Side.AxleParentInverses.Add(GetParentInverse(SkeletalMesh, BoneIndex));
	}
	for (int32 LinkNumber = 1; LinkNumber <= M_Layout.LinksPerSide; ++LinkNumber)
	{
		const int32 BoneIndex = FindNumberedBone(RefSkeleton, LinkPrefix, LinkNumber);
		if (BoneIndex == INDEX_NONE)
		{
			break;
		}
		Side.LinkBones.Add(BoneIndex);
	}
	if (not Side.LinkBones.IsEmpty())
	{
		Side.SideOffset = SkeletalMesh.GetComposedRefPoseMatrix(Side.LinkBones[0]).GetOrigin().Y;
		Side.LinkParentInverse = GetParentInverse(SkeletalMesh, Side.LinkBones[0]);
	}
	Side.Deflections.Init(0.f, Side.AxleBones.Num());
	Side.LinkPoses.SetNum(Side.LinkBones.Num());
	Side.BonePoses.SetNum(Side.AxleBones.Num() + Side.LinkBones.Num());
}

void FTrackLinkAnimProxy::InitSteering()
{
	M_SteeringBase = 0.f;
	const TArray<FTransform>& RestPoses = M_Sides[0].AxleRestPoses;
	const int32 FirstSteered = M_Layout.GetNumLowerRunAxles();
	if (RestPoses.IsEmpty() || FirstSteered == 0 || FirstSteered >= M_Layout.GetNumGroundAxles())
	{
		return;
	}
	const float MiddleOfTrack =
		(RestPoses[0].GetLocation().X + RestPoses[FirstSteered - 1].GetLocation().X) * 0.5f;
	M_SteeringBase = RestPoses[FirstSteered].GetLocation().X - MiddleOfTrack;
}

void FTrackLinkAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds)
{
	Super::PreUpdate(InAnimInstance, DeltaSeconds);
	const UTrackLinkAnimInstance* const Instance = CastChecked<UTrackLinkAnimInstance>(InAnimInstance);
	M_HullTransform = Instance->GetSkelMeshComponent()->GetComponentTransform();
	const UWorld* const World = Instance->GetWorld();
	const double NowSeconds = World ? World->GetTimeSeconds() : M_LastUpdateSeconds + DeltaSeconds;
	M_SecondsSinceUpdate = FMath::Max(DeltaSeconds, static_cast<float>(NowSeconds - M_LastUpdateSeconds));
	M_LastUpdateSeconds = NowSeconds;
	if (const UTrackSuspensionComponent* const Suspension = Instance->GetSuspension())
	{
		Suspension->CopyGroundSamples(M_GroundSamples);
	}
}

void FTrackLinkAnimProxy::Update(const float DeltaSeconds)
{
	using namespace TrackLinkAnimPrivate;
	const bool bHasMoved = not bM_HasPose ||
		not M_HullTransform.GetLocation().Equals(M_LastPosedTransform.GetLocation(), SettledLocationTolerance) ||
		not M_HullTransform.GetRotation().Equals(M_LastPosedTransform.GetRotation(), SettledRotationTolerance);
	if (not bHasMoved && bM_IsSettled)
	{
		return;
	}
	float ForwardDistance = 0.f;
	for (FTrackSideGear& Side : M_Sides)
	{
		ForwardDistance += AdvanceTrack(Side) / NumSides;
	}
	const float SteerLeft = SteerWheels(ForwardDistance);
	float LargestWheelMove = 0.f;
	for (int32 SideIndex = 0; SideIndex < NumSides; ++SideIndex)
	{
		FTrackSideGear& Side = M_Sides[SideIndex];
		if (Side.AxleBones.IsEmpty())
		{
			continue;
		}
		LargestWheelMove = FMath::Max(
			LargestWheelMove,
			MoveWheels(Side, SideIndex * M_Layout.GetNumGroundAxles()));
		PoseSide(Side);
	}
	M_LastPosedTransform = M_HullTransform;
	bM_IsSettled = LargestWheelMove < SettledWheelTolerance && SteerLeft < SettledSteerTolerance;
	bM_HasPose = true;
}

float FTrackLinkAnimProxy::AdvanceTrack(FTrackSideGear& Side) const
{
	const FVector TrackPoint = M_HullTransform.TransformPosition(FVector(0.f, Side.SideOffset, 0.f));
	const double Distance = FVector::DotProduct(
		TrackPoint - Side.LastTrackPoint,
		M_HullTransform.GetRotation().GetForwardVector());
	Side.LastTrackPoint = TrackPoint;
	if (not bM_HasPose || FMath::Abs(Distance) > TrackLinkAnimPrivate::TeleportDistance)
	{
		return 0.f;
	}
	// A vehicle drawn larger than its mesh moves its track by less in the space of the mesh.
	Side.TravelledDistance += Distance / FMath::Max(M_HullTransform.GetScale3D().X, UE_KINDA_SMALL_NUMBER);
	return Distance;
}

float FTrackLinkAnimProxy::SteerWheels(const float ForwardDistance)
{
	using namespace TrackLinkAnimPrivate;
	if (M_SteeringBase == 0.f || not bM_HasPose)
	{
		return 0.f;
	}
	const float Yaw = FMath::FindDeltaAngleRadians(
		M_LastPosedTransform.GetRotation().Rotator().Yaw * UE_DOUBLE_PI / 180.0,
		M_HullTransform.GetRotation().Rotator().Yaw * UE_DOUBLE_PI / 180.0);
	if (FMath::Abs(ForwardDistance) < SmallestSteeredDistance && FMath::Abs(Yaw) < SmallestSteeredYaw)
	{
		return 0.f;
	}
	// Rolling without slip on a curve; in reverse the same turn needs the wheels the other way.
	const float SideStep = Yaw * M_SteeringBase * M_HullTransform.GetScale3D().X;
	const float WantedAngle = FMath::Clamp(
		FMath::Atan2(ForwardDistance < 0.f ? -SideStep : SideStep, FMath::Abs(ForwardDistance)),
		-LargestSteerAngle,
		LargestSteerAngle);
	const float Turn = WantedAngle - M_SteerAngle;
	M_SteerAngle += Turn * (1.f - FMath::Exp(-SteerRate * M_SecondsSinceUpdate));
	return FMath::Abs(Turn);
}

float FTrackLinkAnimProxy::MoveWheels(FTrackSideGear& Side, const int32 FirstSample) const
{
	const FVector Up = M_HullTransform.GetRotation().GetUpVector();
	const float Scale = FMath::Max(M_HullTransform.GetScale3D().X, UE_KINDA_SMALL_NUMBER);
	const int32 NumGroundAxles = M_Layout.GetNumGroundAxles();
	const bool bHasSamples = M_GroundSamples.Num() >= FirstSample + NumGroundAxles;
	const float FollowAlpha = bM_HasPose
		? 1.f - FMath::Exp(-TrackLinkAnimPrivate::WheelFollowRate * M_SecondsSinceUpdate)
		: 1.f;
	float LargestMove = 0.f;
	for (int32 AxleIndex = 0; AxleIndex < NumGroundAxles; ++AxleIndex)
	{
		if (not M_Layout.GetIsSprung(AxleIndex))
		{
			continue;
		}
		float WantedDeflection = 0.f;
		if (bHasSamples && M_GroundSamples[FirstSample + AxleIndex].bHasGround)
		{
			const FVector RestContact = Side.AxleRestPoses[AxleIndex].GetLocation() -
				FVector(0.f, 0.f, M_Layout.GetAxleToGround(AxleIndex));
			WantedDeflection = FMath::Clamp(
				FTrackSuspensionSolver::GetDeflection(
					M_HullTransform.TransformPosition(RestContact),
					Up,
					M_GroundSamples[FirstSample + AxleIndex]) / Scale,
				-M_Layout.MaxDroop,
				M_Layout.MaxCompression);
		}
		const float Move = WantedDeflection - Side.Deflections[AxleIndex];
		Side.Deflections[AxleIndex] += Move * FollowAlpha;
		LargestMove = FMath::Max(LargestMove, FMath::Abs(Move));
	}
	return LargestMove;
}

void FTrackLinkAnimProxy::PoseSide(FTrackSideGear& Side) const
{
	TArray<FVector2f, TInlineAllocator<24>> AxleCentres;
	for (int32 AxleIndex = 0; AxleIndex < Side.AxleBones.Num(); ++AxleIndex)
	{
		const FTransform& RestPose = Side.AxleRestPoses[AxleIndex];
		const FVector Location = RestPose.GetLocation() + FVector(0.f, 0.f, Side.Deflections[AxleIndex]);
		const double SpinAngle = FMath::Fmod(
			Side.TravelledDistance / M_Layout.GetTrackRadius(AxleIndex), static_cast<double>(UE_TWO_PI));
		FQuat Rotation = FQuat(FVector::RightVector, SpinAngle) * RestPose.GetRotation();
		if (M_Layout.Axles[AxleIndex].Role == ETrackAxleRole::Steered)
		{
			Rotation = FQuat(FVector::UpVector, M_SteerAngle) * Rotation;
		}
		Side.BonePoses[AxleIndex] =
			FTransform(Rotation, Location, RestPose.GetScale3D()) * Side.AxleParentInverses[AxleIndex];
		AxleCentres.Emplace(Location.X, Location.Z);
	}
	RTSTrackLinkPath::BuildLoop(M_Layout, AxleCentres, Side.Loop);
	RTSTrackLinkPath::PlaceLinks(Side.Loop, Side.TravelledDistance, Side.LinkPoses);
	for (int32 LinkIndex = 0; LinkIndex < Side.LinkPoses.Num(); ++LinkIndex)
	{
		const FTrackLinkPose& Link = Side.LinkPoses[LinkIndex];
		Side.BonePoses[Side.AxleBones.Num() + LinkIndex] = FTransform(
			FQuat(Link.GetRotation()),
			FVector(Link.Middle.X, Side.SideOffset, Link.Middle.Y)) * Side.LinkParentInverse;
	}
}

bool FTrackLinkAnimProxy::Evaluate(FPoseContext& Output)
{
	if (bM_HasAnimGraph)
	{
		EvaluateAnimationNode(Output);
	}
	else
	{
		Output.ResetToRefPose();
	}
	if (not bM_HasPose)
	{
		return true;
	}
	for (const FTrackSideGear& Side : M_Sides)
	{
		CopySideToPose(Side, Output);
	}
	return true;
}

void FTrackLinkAnimProxy::CopySideToPose(const FTrackSideGear& Side, FPoseContext& Output)
{
	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	const auto CopyBone = [&](const int32 MeshBoneIndex, const FTransform& BonePose)
	{
		const FCompactPoseBoneIndex PoseIndex =
			BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBoneIndex));
		// Lower detail levels leave out part of the links.
		if (PoseIndex != INDEX_NONE)
		{
			Output.Pose[PoseIndex] = BonePose;
		}
	};
	for (int32 AxleIndex = 0; AxleIndex < Side.AxleBones.Num(); ++AxleIndex)
	{
		CopyBone(Side.AxleBones[AxleIndex], Side.BonePoses[AxleIndex]);
	}
	for (int32 LinkIndex = 0; LinkIndex < Side.LinkBones.Num(); ++LinkIndex)
	{
		CopyBone(Side.LinkBones[LinkIndex], Side.BonePoses[Side.AxleBones.Num() + LinkIndex]);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Instance

FAnimInstanceProxy* UTrackLinkAnimInstance::CreateAnimInstanceProxy()
{
	return new FTrackLinkAnimProxy(this);
}

void UTrackLinkAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	InitRunningGear();
}

void UTrackLinkAnimInstance::NativeBeginPlay()
{
	Super::NativeBeginPlay();
	// The other components of a Blueprint vehicle do not exist yet when the mesh starts its anim instance.
	InitRunningGear();
}

UMaterialInterface* UTrackLinkAnimInstance::ChooseTrackMaterial(UMaterialInterface* VehicleMaterial) const
{
	const USkeletalMeshComponent* const MeshComponent = GetSkelMeshComponent();
	const UTrackRunningGearData* const RunningGear =
		MeshComponent ? UTrackRunningGearData::FindOn(MeshComponent->GetSkeletalMeshAsset()) : nullptr;
	return RunningGear && RunningGear->TrackMaterial ? RunningGear->TrackMaterial.Get() : VehicleMaterial;
}

void UTrackLinkAnimInstance::InitRunningGear()
{
	const USkeletalMeshComponent* const MeshComponent = GetSkelMeshComponent();
	const USkeletalMesh* const SkeletalMesh = IsValid(MeshComponent) ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (not IsValid(SkeletalMesh))
	{
		return;
	}
	const AActor* const Owner = MeshComponent->GetOwner();
	M_Suspension = IsValid(Owner) ? Owner->FindComponentByClass<UTrackSuspensionComponent>() : nullptr;
	const UTrackRunningGearData* const RunningGear = UTrackRunningGearData::FindOn(SkeletalMesh);
	GetProxyOnGameThread<FTrackLinkAnimProxy>().InitRunningGear(
		*SkeletalMesh,
		RunningGear ? RunningGear->Layout : FTrackRunningGearLayout());
}
