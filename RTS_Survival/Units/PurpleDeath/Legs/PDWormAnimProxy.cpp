// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormAnimProxy.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDWormAnimProxyPrivate
{
	const FName MouthSocket(TEXT("Mouth"));
	// Turn of a jaw that is wide open, in radians.
	constexpr double JawTurn = 0.7;
	// How far the stylet comes out of the mouth.
	constexpr double StyletReach = 45.0;
	constexpr double RayUp = 400.0;
	constexpr double RayDown = 1000.0;
	// Room for a strike within the next frame. The bounds shrink again only when they are far too large.
	constexpr double SpareBounds = 1.25;
	constexpr double FarTooLarge = 1.6;
	// After a longer time without a pose nobody has seen the way that it made.
	constexpr double LongestGap = 1.0;
}

FPDWormAnimProxy::FPDWormAnimProxy(UAnimInstance* Instance)
	: FAnimInstanceProxy(Instance)
{
}

FPDWormAnimProxy::~FPDWormAnimProxy()
{
	M_Timing->Unwatch();
}

void FPDWormAnimProxy::InitWorm(USkeletalMeshComponent* Mesh, const EPDWormWay Way)
{
	bM_IsReady = false;
	const USkeletalMesh* const Asset = IsValid(Mesh) ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (not IsValid(Asset))
	{
		return;
	}
	FString Problem;
	FPDWormRig Rig;
	if (not Rig.Read(FPDLegsAnimProxy::ReadBones(*Asset), Problem))
	{
		RTSFunctionLibrary::ReportError("The skeleton does not suit a Purple Death worm: " + Problem +
			"\n Mesh: " + Asset->GetName() + "\n See FPDWormAnimProxy::InitWorm");
		return;
	}
	const USkeletalMeshSocket* const Mouth = Asset->FindSocket(PDWormAnimProxyPrivate::MouthSocket);
	const int32 MouthBone = IsValid(Mouth) ? Asset->GetRefSkeleton().FindBoneIndex(Mouth->BoneName) : INDEX_NONE;
	if (Rig.Bones.IsValidIndex(MouthBone))
	{
		const FVector Place = Rig.Bones[MouthBone].RestPose.TransformPosition(Mouth->RelativeLocation);
		Rig.HeadLength = Place.X - Rig.Bones[Rig.Head].RestPose.GetLocation().X;
	}
	M_Solver = FPDWormSolver();
	M_Solver.Init(MoveTemp(Rig), Way, Mesh->GetUniqueID());
	M_WorldSeconds = -1.0;
	bM_HasRestarted = false;
	bM_IsReady = true;
	Mesh->bEnableUpdateRateOptimizations = false;
	// The only physics body sits on the root: bounds made from it would hold almost nothing of the worm.
	Mesh->bComponentUseFixedSkelBounds = true;
	M_GroundTrace.Read(*Mesh);
	M_Timing->Watch(*Mesh);
}

bool FPDWormAnimProxy::StartCoil(USkeletalMeshComponent* Mesh, AActor* Vehicle)
{
	if (not bM_IsReady || not bM_HasRestarted || not IsValid(Mesh) || not IsValid(Vehicle) || M_VehicleActor.IsValid() ||
		not M_Vehicle.Read(*Vehicle) || not M_Solver.StartCoil(M_Vehicle.GetTarget(), M_Vehicle.GetHull()))
	{
		return false;
	}
	M_VehicleActor = Vehicle;
	// The vehicle moves first, or the coils would trail a frame behind.
	Mesh->AddTickPrerequisiteActor(Vehicle);
	return true;
}

void FPDWormAnimProxy::StartDeath(const bool bSinksAway)
{
	if (bM_IsReady && bM_HasRestarted)
	{
		M_Solver.StartDeath(bSinksAway);
	}
}

void FPDWormAnimProxy::FollowVehicle(USkeletalMeshComponent& Mesh)
{
	if (M_Solver.GetIsOnVehicle() && M_Vehicle.Update())
	{
		M_Solver.MoveVehicle(M_Vehicle.GetTarget(), M_Vehicle.GetHull());
		return;
	}
	if (M_Solver.GetIsOnVehicle())
	{
		// Nothing left to hold on to.
		M_Solver.StopCoil();
		return;
	}
	if (M_VehicleActor.IsValid())
	{
		Mesh.RemoveTickPrerequisiteActor(M_VehicleActor.Get());
	}
	M_VehicleActor.Reset();
}

void FPDWormAnimProxy::FitBounds(USkeletalMeshComponent& Mesh) const
{
	using namespace PDWormAnimProxyPrivate;
	const TArray<FVector>& Joints = M_Solver.GetPose().Joints;
	const USkeletalMesh* const Asset = Mesh.GetSkeletalMeshAsset();
	if (Joints.IsEmpty() || not IsValid(Asset))
	{
		return;
	}
	const FBoxSphereBounds Straight = Asset->GetBounds();
	const FVector Extent = Straight.BoxExtent.ComponentMax(FVector::OneVector);
	// The skin and its thorns stand out from the joints.
	const FVector Skin(2.0 * M_Solver.GetRig().BodyRadius);
	double Needed = (((M_DrawnTransform.InverseTransformPosition(M_Solver.GetMouth()) - Straight.Origin).GetAbs() + Skin) / Extent).GetMax();
	for (const FVector& Joint : Joints)
	{
		const FVector Off = (M_DrawnTransform.InverseTransformPosition(Joint) - Straight.Origin).GetAbs() + Skin;
		Needed = FMath::Max(Needed, (Off / Extent).GetMax());
	}
	if (Mesh.BoundsScale < Needed || Mesh.BoundsScale > Needed * SpareBounds * FarTooLarge)
	{
		Mesh.SetBoundsScale(Needed * SpareBounds);
	}
}

void FPDWormAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds)
{
	using namespace PDWormAnimProxyPrivate;
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	USkeletalMeshComponent* const Mesh = InAnimInstance->GetSkelMeshComponent();
	const UWorld* const World = InAnimInstance->GetWorld();
	if (not bM_IsReady || not IsValid(Mesh) || not World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const double Seconds = M_WorldSeconds < 0.0 ? 0.0 : Now - M_WorldSeconds;
	M_WorldSeconds = Now;
	M_DrawnTransform = M_Timing->GetDrawnTransform(Mesh->GetComponentTransform(), Seconds);
	FollowVehicle(*Mesh);
	if (M_Solver.GetIsOnVehicle())
	{
		// Attached to the vehicle both move as one, so nothing is guessed.
		M_DrawnTransform = Mesh->GetComponentTransform();
	}
	const bool bIsUnseen = Seconds > LongestGap && M_Solver.GetPhase() == EPDWormPhase::Crawls;
	if (not bM_HasRestarted || bIsUnseen)
	{
		M_Solver.Restart(M_DrawnTransform);
		bM_HasRestarted = true;
	}
	M_PendingSeconds = bIsUnseen ? 0.0 : FMath::Min(Seconds, LongestGap);
	FitBounds(*Mesh);
	AskGround(*World, Mesh->GetOwner());
}

void FPDWormAnimProxy::AskGround(const UWorld& World, const AActor* Owner)
{
	using namespace PDWormAnimProxyPrivate;
	M_Solver.GetGroundQuestions(M_Questions);
	for (const FPDWormQuestion& Question : M_Questions)
	{
		FVector Ground = FVector::ZeroVector;
		const FVector From(Question.From.X, Question.From.Y, M_Solver.GetGround() + RayUp);
		if (M_GroundTrace.Trace(World, Owner, From, From - FVector(0.0, 0.0, RayUp + RayDown), Ground))
		{
			M_Solver.AnswerGround(Question.Joint, Ground.Z);
		}
	}
}

void FPDWormAnimProxy::Update(const float DeltaSeconds)
{
	FAnimInstanceProxy::Update(DeltaSeconds);
	if (bM_IsReady && bM_HasRestarted)
	{
		M_Solver.Update(M_DrawnTransform, M_PendingSeconds);
		M_PendingSeconds = 0.0;
	}
}

bool FPDWormAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (bM_IsReady && bM_HasRestarted && M_Solver.GetPose().Joints.Num() == M_Solver.GetRig().Spine.Num() + 1)
	{
		PoseSpine(Output);
		PoseMouth(Output);
	}
	return true;
}

FCompactPoseBoneIndex FPDWormAnimProxy::GetIndex(const FPoseContext& Output, const int32 Bone)
{
	return Bone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE)
		: Output.Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(Bone));
}

void FPDWormAnimProxy::PoseSpine(FPoseContext& Output) const
{
	const FPDWormRig& Rig = M_Solver.GetRig();
	const FPDWormPose& Pose = M_Solver.GetPose();
	const int32 Root = Rig.Bones[Rig.Spine[0]].Parent;
	FTransform Parent = Root == INDEX_NONE ? FTransform::Identity : Rig.Bones[Root].RestPose;
	for (int32 Joint = 0; Joint < Pose.Joints.Num(); ++Joint)
	{
		const int32 Bone = Joint < Rig.Spine.Num() ? Rig.Spine[Joint] : Rig.Head;
		const FTransform InWorld(Pose.Rotations[Joint] * Rig.Bones[Bone].RestPose.GetRotation(), Pose.Joints[Joint]);
		FTransform Place = InWorld.GetRelativeTransform(M_DrawnTransform);
		// It swells across, never along, so that no bone gets longer.
		Place.SetScale3D(FVector(1.0, Pose.Swellings[Joint], Pose.Swellings[Joint]));
		const FCompactPoseBoneIndex Index = GetIndex(Output, Bone);
		if (Index != INDEX_NONE)
		{
			Output.Pose[Index] = Place.GetRelativeTransform(Parent);
		}
		Parent = Place;
	}
}

void FPDWormAnimProxy::PoseMouth(FPoseContext& Output) const
{
	using namespace PDWormAnimProxyPrivate;
	const FPDWormRig& Rig = M_Solver.GetRig();
	const FQuat ToHead = Rig.Bones[Rig.Head].RestPose.GetRotation().Inverse();
	const double Opening = JawTurn * M_Solver.GetJaws();
	for (const FPDWormJaw& Jaw : Rig.Jaws)
	{
		const FCompactPoseBoneIndex Index = GetIndex(Output, Jaw.Bone);
		if (Index != INDEX_NONE)
		{
			Output.Pose[Index].SetRotation(ToHead * FQuat(Jaw.Hinge, Opening) * Rig.Bones[Jaw.Bone].RestPose.GetRotation());
		}
	}
	const FCompactPoseBoneIndex Stylet = GetIndex(Output, Rig.Stylet);
	if (Stylet != INDEX_NONE)
	{
		Output.Pose[Stylet].AddToTranslation(ToHead.RotateVector(FVector::ForwardVector) * (StyletReach * M_Solver.GetStylet()));
	}
}
