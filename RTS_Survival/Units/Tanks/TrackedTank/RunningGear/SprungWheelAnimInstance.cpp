// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SprungWheelAnimInstance.h"

#include "Animation/AnimationPoseData.h"
#include "Animation/AnimMontageEvaluationState.h"
#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TrackRunningGearData.h"
#include "TrackSuspensionComponent.h"

namespace SprungWheelAnimPrivate
{
	// These rates match the sprung wheels of the tracked and half-tracked chassis.
	constexpr float WheelFollowRate = 22.f;
	constexpr float SteerRate = 7.f;
	// Fastest a wheel goes up or down (cm/s): at the lip of a crater it swings over instead of jumping there in one frame.
	constexpr float FastestWheelTravel = 200.f;
	constexpr double SmallestSteeredDistance = 0.05;
	constexpr double SmallestSteeredYaw = 0.0002;
	// Rebase motion after a jump or a stretch without animation updates. The teleport flag of a move says nothing: the
	// net code of a guest may set it on every step.
	constexpr double TeleportDistance = 500.0;
	constexpr double TeleportAngle = UE_DOUBLE_PI / 4.0;
	constexpr double LongestMotionInterval = 0.25;
	constexpr double LongestSmoothingStep = 0.05;
}

double FSprungWheelMotion::GetPivotX(const TConstArrayView<double> AxleX, const int32 NumRoadAxles)
{
	if (AxleX.IsEmpty())
	{
		return 0.0;
	}
	const int32 RoadCount = FMath::Clamp(NumRoadAxles, 0, AxleX.Num());
	if (RoadCount == 0)
	{
		return (AxleX[0] + AxleX.Last()) * 0.5;
	}
	double SumX = 0.0;
	for (int32 AxleIndex = 0; AxleIndex < RoadCount; ++AxleIndex)
	{
		SumX += AxleX[AxleIndex];
	}
	return SumX / RoadCount;
}

float FSprungWheelMotion::GetSteerAngle(
	const FVector2D& Offset, const float MaxSteerAngle, const float PreviousAngle) const
{
	using namespace SprungWheelAnimPrivate;
	const double Distance = FMath::Abs(PivotTravel.X);
	const double LateralStep = Yaw * Offset.X;
	if (Distance < SmallestSteeredDistance)
	{
		if (FMath::Abs(Yaw) < SmallestSteeredYaw)
		{
			return PreviousAngle;
		}
		// During a pivot, a tiny reversal of hull drift must not swap the steering lock.
		return LateralStep == 0.0 ? 0.f : (LateralStep > 0.0 ? MaxSteerAngle : -MaxSteerAngle);
	}
	const double Direction = PivotTravel.X < 0.0 ? -1.0 : 1.0;
	const double ForwardStep = FMath::Max(Distance - Direction * Yaw * Offset.Y, UE_DOUBLE_SMALL_NUMBER);
	return FMath::Clamp(static_cast<float>(FMath::Atan2(Direction * LateralStep, ForwardStep)),
		-MaxSteerAngle, MaxSteerAngle);
}

double FSprungWheelMotion::GetRolledDistance(const FVector2D& Offset, const float SteerAngle) const
{
	double SteerSin;
	double SteerCos;
	FMath::SinCos(&SteerSin, &SteerCos, static_cast<double>(SteerAngle));
	return (PivotTravel.X - Yaw * Offset.Y) * SteerCos + (PivotTravel.Y + Yaw * Offset.X) * SteerSin;
}

FSprungWheelAnimProxy::FSprungWheelAnimProxy(UAnimInstance* Instance)
	: FAnimInstanceProxy(Instance)
{
}

void FSprungWheelAnimProxy::Initialize(UAnimInstance* InAnimInstance)
{
	FAnimInstanceProxy::Initialize(InAnimInstance);
	M_MontageSlots.Reset();
	M_RegisteredMontageSlots.Reset();
}

void FSprungWheelAnimProxy::InitRunningGear(const USkeletalMesh& SkeletalMesh, const FTrackRunningGearLayout& Layout)
{
	M_Wheels.Reset();
	M_GroundSamples.Reset();
	bM_HasPose = false;
	if (not Layout.GetIsWheeled() || not Layout.GetIsValid())
	{
		return;
	}
	const FReferenceSkeleton& RefSkeleton = SkeletalMesh.GetRefSkeleton();
	const int32 NumAxles = Layout.GetNumAxles();
	M_Wheels.Reserve(NumAxles * 2);
	for (const bool bIsLeft : {true, false})
	{
		for (const FTrackAxle& Axle : Layout.Axles)
		{
			const FName Bone = bIsLeft ? Axle.LeftBone : Axle.RightBone;
			const int32 BoneIndex = RefSkeleton.FindBoneIndex(Bone);
			if (BoneIndex == INDEX_NONE)
			{
				M_Wheels.Reset();
				return;
			}
			FWheel& Wheel = M_Wheels.AddDefaulted_GetRef();
			Wheel.BoneIndex = BoneIndex;
			Wheel.State.Bone = Bone;
			Wheel.Radius = Axle.Radius;
			Wheel.bSteered = Axle.Role == ETrackAxleRole::Steered;
			Wheel.RestPose = FTransform(SkeletalMesh.GetComposedRefPoseMatrix(BoneIndex));
			const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
			Wheel.ParentRestPose = ParentIndex == INDEX_NONE
				? FTransform::Identity : FTransform(SkeletalMesh.GetComposedRefPoseMatrix(ParentIndex));
			Wheel.RestContact = Wheel.RestPose.GetLocation() - FVector(0.0, 0.0, Wheel.Radius);
		}
	}
	TArray<double, TInlineAllocator<8>> AxleX;
	int32 NumRoadAxles = 0;
	for (int32 AxleIndex = 0; AxleIndex < NumAxles; ++AxleIndex)
	{
		const FWheel& Left = M_Wheels[AxleIndex];
		const FWheel& Right = M_Wheels[NumAxles + AxleIndex];
		AxleX.Add((Left.RestPose.GetLocation().X + Right.RestPose.GetLocation().X) * 0.5);
		NumRoadAxles += Left.bSteered ? 0 : 1;
	}
	M_PivotX = FSprungWheelMotion::GetPivotX(AxleX, NumRoadAxles);
	for (FWheel& Wheel : M_Wheels)
	{
		const FVector& Centre = Wheel.RestPose.GetLocation();
		Wheel.PivotOffset = FVector2D(Centre.X - M_PivotX, Centre.Y);
	}
	M_MaxCompression = Layout.MaxCompression;
	M_MaxDroop = Layout.MaxDroop;
	M_MaxSteerAngle = Layout.MaxSteerAngle;
}

void FSprungWheelAnimProxy::CopyWheelStates(TArray<FSprungWheelState>& OutStates) const
{
	OutStates.Reset(M_Wheels.Num());
	for (const FWheel& Wheel : M_Wheels)
	{
		OutStates.Add(Wheel.State);
	}
}

void FSprungWheelAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	USprungWheelAnimInstance& Instance = *CastChecked<USprungWheelAnimInstance>(InAnimInstance);
	const UWorld* const World = Instance.GetWorld();
	M_UpdateSeconds = World ? World->GetTimeSeconds() : M_UpdateSeconds + DeltaSeconds;
	const UTrackSuspensionComponent* const Suspension = Instance.FindSuspension();
	if (IsValid(Suspension))
	{
		Suspension->CopyGroundSamples(M_GroundSamples);
		return;
	}
	M_GroundSamples.Reset();
}

TOptional<FSprungWheelMotion> FSprungWheelAnimProxy::GetMotion(const double Scale, const double ElapsedSeconds) const
{
	using namespace SprungWheelAnimPrivate;
	const FTransform& Hull = GetComponentTransform();
	const FQuat Rotation = Hull.GetRotation();
	const FQuat LastRotation = M_LastPosedTransform.GetRotation();
	if (not bM_HasPose || ElapsedSeconds > LongestMotionInterval ||
		FVector::DistSquared(Hull.GetLocation(), M_LastPosedTransform.GetLocation()) > FMath::Square(TeleportDistance) ||
		Rotation.AngularDistance(LastRotation) > TeleportAngle)
	{
		return {};
	}

	const FVector Pivot(M_PivotX, 0.0, 0.0);
	const FVector Chord = Hull.TransformPosition(Pivot) - M_LastPosedTransform.TransformPosition(Pivot);
	const FQuat MidRotation = FQuat::Slerp(LastRotation, Rotation, 0.5);
	const double Yaw = FMath::FindDeltaAngleRadians(
		FMath::DegreesToRadians(LastRotation.Rotator().Yaw), FMath::DegreesToRadians(Rotation.Rotator().Yaw));
	const double HalfYaw = Yaw * 0.5;
	// Use the arc rather than its chord when driving through a turn.
	const double ArcScale = FMath::Abs(HalfYaw) > UE_DOUBLE_SMALL_NUMBER ? HalfYaw / FMath::Sin(HalfYaw) : 1.0;
	const FVector LocalTravel = MidRotation.UnrotateVector(Chord) * (ArcScale / Scale);
	return FSprungWheelMotion{FVector2D(LocalTravel), Yaw};
}

float FSprungWheelAnimProxy::GetWantedDeflection(const FWheel& Wheel, const int32 WheelIndex, const double Scale) const
{
	if (not M_GroundSamples.IsValidIndex(WheelIndex) || not M_GroundSamples[WheelIndex].bHasGround)
	{
		return 0.f;
	}
	const FTransform& Hull = GetComponentTransform();
	const float Deflection = FTrackSuspensionSolver::GetDeflection(
		Hull.TransformPosition(Wheel.RestContact), Hull.GetRotation().GetUpVector(), M_GroundSamples[WheelIndex]);
	return FMath::Clamp(static_cast<float>(Deflection / Scale), -M_MaxDroop, M_MaxCompression);
}

void FSprungWheelAnimProxy::Update(const float DeltaSeconds)
{
	using namespace SprungWheelAnimPrivate;
	const FTransform& Hull = GetComponentTransform();
	const double Scale = FMath::Max(Hull.GetScale3D().X, UE_DOUBLE_KINDA_SMALL_NUMBER);
	const double ElapsedSeconds = FMath::Max(static_cast<double>(DeltaSeconds), M_UpdateSeconds - M_LastPoseSeconds);
	const TOptional<FSprungWheelMotion> Motion = GetMotion(Scale, ElapsedSeconds);
	// Hold the last pose through a discontinuity. The ground samples can still be from the previous location.
	if (Motion.IsSet() || not bM_HasPose)
	{
		const float Step = static_cast<float>(FMath::Clamp(ElapsedSeconds, 0.0, LongestSmoothingStep));
		UpdateWheels(Motion.Get(FSprungWheelMotion()), Step, Scale);
	}
	M_LastPosedTransform = Hull;
	M_LastPoseSeconds = M_UpdateSeconds;
	bM_HasPose = true;
}

void FSprungWheelAnimProxy::UpdateWheels(const FSprungWheelMotion& Motion, const float StepSeconds, const double Scale)
{
	using namespace SprungWheelAnimPrivate;
	const float FollowAlpha = bM_HasPose ? 1.f - FMath::Exp(-WheelFollowRate * StepSeconds) : 1.f;
	const float SteerAlpha = 1.f - FMath::Exp(-SteerRate * StepSeconds);
	for (int32 WheelIndex = 0; WheelIndex < M_Wheels.Num(); ++WheelIndex)
	{
		FWheel& Wheel = M_Wheels[WheelIndex];
		FSprungWheelState& State = Wheel.State;
		const float Travel = (GetWantedDeflection(Wheel, WheelIndex, Scale) - State.Deflection) * FollowAlpha;
		const float LargestTravel = bM_HasPose ? FastestWheelTravel * StepSeconds : MAX_flt;
		State.Deflection += FMath::Clamp(Travel, -LargestTravel, LargestTravel);
		if (Wheel.bSteered)
		{
			const float WantedAngle = Motion.GetSteerAngle(Wheel.PivotOffset, M_MaxSteerAngle, State.SteerAngle);
			State.SteerAngle = FMath::Lerp(State.SteerAngle, WantedAngle, SteerAlpha);
		}
		State.RolledDistance += Motion.GetRolledDistance(Wheel.PivotOffset, State.SteerAngle);
	}
}

void FSprungWheelAnimProxy::UpdateAnimationNode(const FAnimationUpdateContext& Context)
{
	M_MontageSlots.Reset();
	// The engine snapshot also includes paused and blending-out montages with pose weight.
	for (const FMontageEvaluationState& MontageState : GetMontageEvaluationData())
	{
		const UAnimMontage* const Montage = MontageState.Montage.Get();
		if (not Montage)
		{
			continue;
		}
		for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
		{
			UpdateMontageSlot(Track.SlotName, Context.GetFinalBlendWeight());
		}
	}
}

void FSprungWheelAnimProxy::UpdateMontageSlot(const FName SlotName, const float GlobalWeight)
{
	const bool bAlreadyUpdated = M_MontageSlots.ContainsByPredicate([SlotName](const FMontageSlot& Slot)
	{
		return Slot.Name == SlotName;
	});
	if (bAlreadyUpdated)
	{
		return;
	}
	if (not M_RegisteredMontageSlots.Contains(SlotName))
	{
		RegisterSlotNodeWithAnimInstance(SlotName);
		M_RegisteredMontageSlots.Add(SlotName);
	}
	FMontageSlot& Slot = M_MontageSlots.AddDefaulted_GetRef();
	Slot.Name = SlotName;
	GetSlotWeight(SlotName, Slot.Weight.SlotNodeWeight, Slot.Weight.SourceWeight, Slot.Weight.TotalNodeWeight);
	UpdateSlotNodeWeight(SlotName, Slot.Weight.SlotNodeWeight, GlobalWeight);
}

void FSprungWheelAnimProxy::EvaluateMontageSlots(FPoseContext& Output)
{
	FPoseContext Source(Output);
	const FAnimationPoseData SourcePoseData(Source);
	FAnimationPoseData OutputPoseData(Output);
	for (const FMontageSlot& Slot : M_MontageSlots)
	{
		if (Slot.Weight.SlotNodeWeight <= ZERO_ANIMWEIGHT_THRESH)
		{
			continue;
		}
		Source = Output;
		SlotEvaluatePose(Slot.Name, SourcePoseData, Slot.Weight.SourceWeight, OutputPoseData,
			Slot.Weight.SlotNodeWeight, Slot.Weight.TotalNodeWeight);
	}
}

bool FSprungWheelAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (not M_MontageSlots.IsEmpty())
	{
		EvaluateMontageSlots(Output);
	}
	// Unanimated wheels get reference transforms from full-body slots. Apply suspension last to preserve the wheel pose.
	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	for (const FWheel& Wheel : M_Wheels)
	{
		const FCompactPoseBoneIndex PoseIndex = BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(Wheel.BoneIndex));
		if (PoseIndex == INDEX_NONE)
		{
			continue;
		}
		const FSprungWheelState& State = Wheel.State;
		const double SpinAngle = FMath::Fmod(State.RolledDistance / Wheel.Radius, UE_DOUBLE_TWO_PI);
		const FQuat Rotation = FQuat(FVector::UpVector, State.SteerAngle) *
			FQuat(FVector::RightVector, SpinAngle) * Wheel.RestPose.GetRotation();
		const FVector Location = Wheel.RestPose.GetLocation() + FVector(0.0, 0.0, State.Deflection);
		const FTransform Pose(Rotation, Location, Wheel.RestPose.GetScale3D());
		Output.Pose[PoseIndex] = Pose.GetRelativeTransform(Wheel.ParentRestPose);
	}
	return true;
}

void USprungWheelAnimInstance::CopyWheelStates(TArray<FSprungWheelState>& OutStates) const
{
	GetProxyOnGameThread<FSprungWheelAnimProxy>().CopyWheelStates(OutStates);
}

FAnimInstanceProxy* USprungWheelAnimInstance::CreateAnimInstanceProxy()
{
	return new FSprungWheelAnimProxy(this);
}

void USprungWheelAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	const USkeletalMeshComponent* const Mesh = GetSkelMeshComponent();
	const USkeletalMesh* const SkeletalMesh = IsValid(Mesh) ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (not IsValid(SkeletalMesh))
	{
		return;
	}
	const UTrackRunningGearData* const RunningGear = UTrackRunningGearData::FindOn(SkeletalMesh);
	GetProxyOnGameThread<FSprungWheelAnimProxy>().InitRunningGear(
		*SkeletalMesh, RunningGear ? RunningGear->Layout : FTrackRunningGearLayout());
}

const UTrackSuspensionComponent* USprungWheelAnimInstance::FindSuspension()
{
	if (not M_Suspension.IsValid())
	{
		const AActor* const Owner = GetOwningActor();
		M_Suspension = IsValid(Owner) ? Owner->FindComponentByClass<UTrackSuspensionComponent>() : nullptr;
	}
	return M_Suspension.Get();
}
