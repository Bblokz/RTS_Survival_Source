// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsAnimProxy.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PDLegsData.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDLegsAnimProxyPrivate
{
	// Further from every camera than this many leg lengths, nobody sees where a claw stands to the centimetre.
	constexpr double FarLegLengths = 90.0;
	constexpr float UnseenSeconds = 1.f;
	constexpr double LongestPrediction = 0.05;
	// The end of a quill or tube on the creature's back; it strikes the ground like the body does.
	const FName MuzzleSocket(TEXT("Muzzle"));
	constexpr double MuzzleRadius = 35.0;
	// It falls out of the bounds of the standing mesh and must not vanish at the edge of the screen.
	constexpr float DeadBoundsScale = 2.f;
	// During a jump the mesh is drawn as far from its component as the creature jumps.
	constexpr float GrabBoundsScale = 4.f;
	const FName StingSocket(TEXT("Sting"));
	const FName SwellBone(TEXT("swell"));
	// Of a creature that is carried: how fast its legs go slack or find the ground, and how far they fold inward.
	constexpr double HangSeconds = 0.25;
	constexpr double HangFold = 28.0 * UE_DOUBLE_PI / 180.0;
	constexpr double DanglesRoot = 0.06;
	constexpr double DanglesKnee = 0.09;
}

void FPDLegsPoseTiming::Watch(USkeletalMeshComponent& Mesh)
{
	Unwatch();
	M_Mesh = &Mesh;
	M_Handle = Mesh.TransformUpdated.AddSP(this, &FPDLegsPoseTiming::OnMoved);
}

void FPDLegsPoseTiming::Unwatch()
{
	if (M_Mesh.IsValid())
	{
		M_Mesh->TransformUpdated.Remove(M_Handle);
	}
	M_Mesh.Reset();
	bM_HasLast = false;
	bM_MovesLate = false;
}

void FPDLegsPoseTiming::OnMoved(USceneComponent* Moved, EUpdateTransformFlags Flags, ETeleportType Teleport)
{
	bM_MovesLate |= bM_HasLast && M_LastFrame == GFrameCounter;
}

FTransform FPDLegsPoseTiming::GetDrawnTransform(const FTransform& Component, const double Seconds)
{
	using namespace PDLegsAnimProxyPrivate;
	FTransform Drawn = Component;
	if (bM_MovesLate && bM_HasLast && M_LastSeconds > UE_DOUBLE_KINDA_SMALL_NUMBER && Seconds < LongestPrediction)
	{
		// It will move as far again as it did in the frame before.
		const double Share = Seconds / M_LastSeconds;
		const FVector Travel = Component.GetLocation() - M_LastTransform.GetLocation();
		const FQuat Turn = Component.GetRotation() * M_LastTransform.GetRotation().Inverse();
		Drawn.AddToTranslation(Travel * Share);
		Drawn.SetRotation((FQuat::Slerp(FQuat::Identity, Turn, FMath::Min(Share, 1.0)) * Component.GetRotation()).GetNormalized());
	}
	M_LastTransform = Component;
	M_LastSeconds = Seconds;
	M_LastFrame = GFrameCounter;
	bM_HasLast = true;
	bM_MovesLate = false;
	return Drawn;
}

FPDLegsAnimProxy::FPDLegsAnimProxy(UAnimInstance* Instance)
	: FAnimInstanceProxy(Instance)
{
}

FPDLegsAnimProxy::~FPDLegsAnimProxy()
{
	M_Timing->Unwatch();
}

TArray<FPDRigBone> FPDLegsAnimProxy::ReadBones(const USkeletalMesh& Mesh)
{
	const FReferenceSkeleton& Skeleton = Mesh.GetRefSkeleton();
	TArray<FPDRigBone> Bones;
	Bones.Reserve(Skeleton.GetNum());
	for (int32 Bone = 0; Bone < Skeleton.GetNum(); ++Bone)
	{
		FPDRigBone& RigBone = Bones.AddDefaulted_GetRef();
		RigBone.Name = Skeleton.GetBoneName(Bone).ToString();
		RigBone.Parent = Skeleton.GetParentIndex(Bone);
		RigBone.RestPose = FTransform(Mesh.GetComposedRefPoseMatrix(Bone));
	}
	return Bones;
}

TArray<FPDHullBall> FPDLegsAnimProxy::ReadHull(const USkeletalMesh& Mesh, const TConstArrayView<FPDRigBone> Bones)
{
	TArray<FPDHullBall> Hull;
	const UPhysicsAsset* const Physics = Mesh.GetPhysicsAsset();
	if (not IsValid(Physics))
	{
		return Hull;
	}
	for (const USkeletalBodySetup* const Setup : Physics->SkeletalBodySetups)
	{
		const int32 Bone = IsValid(Setup) ? Mesh.GetRefSkeleton().FindBoneIndex(Setup->BoneName) : INDEX_NONE;
		if (not Bones.IsValidIndex(Bone))
		{
			continue;
		}
		const FTransform& Place = Bones[Bone].RestPose;
		for (const FKSphereElem& Sphere : Setup->AggGeom.SphereElems)
		{
			Hull.Add({Place.TransformPosition(Sphere.Center), Sphere.Radius});
		}
		for (const FKSphylElem& Capsule : Setup->AggGeom.SphylElems)
		{
			const FVector HalfLength = Capsule.Rotation.RotateVector(FVector(0.0, 0.0, 0.5 * Capsule.Length));
			Hull.Add({Place.TransformPosition(Capsule.Center - HalfLength), Capsule.Radius});
			Hull.Add({Place.TransformPosition(Capsule.Center + HalfLength), Capsule.Radius});
		}
	}
	return Hull;
}

void FPDLegsAnimProxy::InitLegs(USkeletalMeshComponent* Mesh)
{
	const USkeletalMesh* const Asset = IsValid(Mesh) ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (not IsValid(Asset))
	{
		return;
	}
	FString Problem;
	FPDLegRig Rig;
	Rig.Read(ReadBones(*Asset), Problem);
	Rig.SetHull(ReadHull(*Asset, Rig.Bones));
	const USkeletalMeshSocket* const Sting = Asset->FindSocket(PDLegsAnimProxyPrivate::StingSocket);
	const int32 StingBone = IsValid(Sting) ? Asset->GetRefSkeleton().FindBoneIndex(Sting->BoneName) : INDEX_NONE;
	if (Rig.Bones.IsValidIndex(StingBone))
	{
		Rig.Sting = Rig.Bones[StingBone].RestPose.TransformPosition(Sting->RelativeLocation);
	}
	if (not Problem.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("The skeleton does not suit the Purple Death legs: " + Problem +
			"\n Mesh: " + Asset->GetName() + "\n See FPDLegsAnimProxy::InitLegs");
	}
	M_Solver.Init(MoveTemp(Rig), UPDLegsData::GetTuning(Asset), Mesh->GetUniqueID());
	PrepareTurnFrames();
	M_SwellBone = Asset->GetRefSkeleton().FindBoneIndex(PDLegsAnimProxyPrivate::SwellBone);
	M_WorldSeconds = -1.0;
	// Poses that are skipped or blended would drag planted claws over the ground. The solver does less by itself when far.
	Mesh->bEnableUpdateRateOptimizations = false;
	M_GroundTrace.Read(*Mesh);
	M_Timing->Watch(*Mesh);
}

void FPDLegsAnimProxy::StartDeath(USkeletalMeshComponent* Mesh, const bool bSinksAway, const FVector& WorldPush)
{
	using namespace PDLegsAnimProxyPrivate;
	if (not IsValid(Mesh) || M_Solver.GetIsDead())
	{
		return;
	}
	TArray<USceneComponent*> Carried;
	Mesh->GetChildrenComponents(true, Carried);
	TArray<FPDHullBall> Load;
	for (const USceneComponent* const Part : Carried)
	{
		if (IsValid(Part) && Part->DoesSocketExist(MuzzleSocket))
		{
			Load.Add({Part->GetSocketLocation(MuzzleSocket), MuzzleRadius});
		}
	}
	if (bM_IsHanging)
	{
		// It falls from where it hangs.
		bM_IsHanging = false;
		M_Solver.Restart(M_DrawnTransform);
	}
	M_Solver.StartDeath(bSinksAway, WorldPush, Load);
	Mesh->SetBoundsScale(DeadBoundsScale);
}

bool FPDLegsAnimProxy::StartGrab(USkeletalMeshComponent* Mesh, AActor* Vehicle)
{
	if (not IsValid(Mesh) || not IsValid(Vehicle) || M_Solver.GetNeedsVehicle() || not M_Vehicle.Read(*Vehicle) ||
		not M_Solver.StartGrab(M_Vehicle.GetTarget(), M_Vehicle.GetHull()))
	{
		return false;
	}
	M_VehicleActor = Vehicle;
	// The vehicle and its turret move first, or the claws would trail a frame behind.
	Mesh->AddTickPrerequisiteActor(Vehicle);
	M_BoundsBeforeGrab = Mesh->BoundsScale;
	Mesh->SetBoundsScale(PDLegsAnimProxyPrivate::GrabBoundsScale);
	return true;
}

void FPDLegsAnimProxy::StopGrab(USkeletalMeshComponent* Mesh, const bool bDead, const bool bSinksAway)
{
	if (bDead)
	{
		StartDeath(Mesh, bSinksAway, FVector::ZeroVector);
		return;
	}
	M_Solver.StopGrab();
}

void FPDLegsAnimProxy::FollowVehicle(USkeletalMeshComponent& Mesh)
{
	if (M_BoundsBeforeGrab < 0.f)
	{
		return;
	}
	if (not M_Solver.GetNeedsVehicle())
	{
		ForgetVehicle(Mesh);
		return;
	}
	if (M_Vehicle.Update())
	{
		M_Solver.MoveGrabbed(M_Vehicle.GetTarget(), M_Vehicle.GetHull());
		return;
	}
	// Nothing left to hold on to.
	M_Solver.StopGrab();
}

void FPDLegsAnimProxy::ForgetVehicle(USkeletalMeshComponent& Mesh)
{
	if (M_VehicleActor.IsValid())
	{
		Mesh.RemoveTickPrerequisiteActor(M_VehicleActor.Get());
	}
	M_VehicleActor.Reset();
	if (not M_Solver.GetIsDead())
	{
		Mesh.SetBoundsScale(M_BoundsBeforeGrab);
	}
	M_BoundsBeforeGrab = -1.f;
}

bool FPDLegsAnimProxy::GetIsFar(const USkeletalMeshComponent& Mesh, const UWorld& World) const
{
	using namespace PDLegsAnimProxyPrivate;
	if (not FApp::CanEverRender())
	{
		return false;
	}
	if (not Mesh.WasRecentlyRendered(UnseenSeconds))
	{
		return true;
	}
	const double Furthest = FarLegLengths * M_Solver.GetRig().Size * M_DrawnTransform.GetScale3D().X;
	for (const FVector& View : World.ViewLocationsRenderedLastFrame)
	{
		if (FVector::DistSquared(View, M_DrawnTransform.GetLocation()) < FMath::Square(Furthest))
		{
			return false;
		}
	}
	return not World.ViewLocationsRenderedLastFrame.IsEmpty();
}

void FPDLegsAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	USkeletalMeshComponent* const Mesh = InAnimInstance->GetSkelMeshComponent();
	const UWorld* const World = InAnimInstance->GetWorld();
	if (not M_Solver.GetIsReady() || not IsValid(Mesh) || not World)
	{
		return;
	}
	// World time, because a mesh that is far away skips updates.
	const double Now = World->GetTimeSeconds();
	const double Seconds = M_WorldSeconds < 0.0 ? 0.0 : Now - M_WorldSeconds;
	M_WorldSeconds = Now;
	M_DrawnTransform = M_Timing->GetDrawnTransform(Mesh->GetComponentTransform(), Seconds);
	if (UpdateHanging(Mesh->GetOwner(), Seconds))
	{
		M_PendingSeconds = 0.0;
		return;
	}
	FollowVehicle(*Mesh);
	if (M_Solver.GetIsDrawnElsewhere())
	{
		// The pose carries the mesh away from its component. On the vehicle both move as one, so nothing is guessed.
		M_DrawnTransform = Mesh->GetComponentTransform();
	}
	M_Solver.SetIsFar(GetIsFar(*Mesh, *World));
	M_PendingSeconds = Seconds;
	if (M_Solver.GetHasToRestart(M_DrawnTransform, Seconds))
	{
		M_Solver.Restart(M_DrawnTransform);
		M_PendingSeconds = 0.0;
	}
	AskGround(*World, Mesh->GetOwner());
}

bool FPDLegsAnimProxy::UpdateHanging(const AActor* const Owner, const double Seconds)
{
	using namespace PDLegsAnimProxyPrivate;
	const bool bHangs = bM_MayHang && not M_Solver.GetIsDead() && not M_Solver.GetIsGrabbing() && IsValid(Owner)
		&& IsValid(Owner->GetAttachParentActor());
	const bool bIsLetGo = bM_IsHanging && not bHangs;
	bM_IsHanging = bHangs;
	const double Change = Seconds / HangSeconds;
	M_HangShare = FMath::Clamp(M_HangShare + (bHangs ? Change : -Change), 0.0, 1.0);
	if (bIsLetGo)
	{
		M_Solver.Restart(M_DrawnTransform);
	}
	return bHangs;
}

void FPDLegsAnimProxy::AskGround(const UWorld& World, const AActor* Owner)
{
	M_Solver.GetGroundQuestions(M_Questions);
	for (const FPDGroundQuestion& Question : M_Questions)
	{
		FVector Ground = FVector::ZeroVector;
		const bool bHasGround = M_GroundTrace.Trace(World, Owner, Question.From, Question.To, Ground);
		M_Solver.AnswerGround(Question.Leg, bHasGround, Ground);
	}
}

void FPDLegsAnimProxy::Update(const float DeltaSeconds)
{
	FAnimInstanceProxy::Update(DeltaSeconds);
	if (M_Solver.GetIsReady() && not bM_IsHanging)
	{
		M_Solver.Update(M_DrawnTransform, M_PendingSeconds);
		M_PendingSeconds = 0.0;
	}
}

void FPDLegsAnimProxy::PrepareTurnFrames()
{
	const TArray<FPDRigBone>& Bones = M_Solver.GetRig().Bones;
	M_TurnFrames.Reset(Bones.Num());
	for (const FPDRigBone& Bone : Bones)
	{
		FTurnFrame& Frame = M_TurnFrames.AddDefaulted_GetRef();
		Frame.FromComponent = Bone.Parent == INDEX_NONE ? FQuat::Identity : Bones[Bone.Parent].RestPose.GetRotation().Inverse();
		Frame.RestRotation = Bone.RestPose.GetRotation();
	}
}

void FPDLegsAnimProxy::SetRotation(FPoseContext& Output, const int32 Bone, const FQuat& Local)
{
	const FCompactPoseBoneIndex Index =
		Output.Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(Bone));
	if (Index != INDEX_NONE)
	{
		Output.Pose[Index].SetRotation(Local);
	}
}

bool FPDLegsAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (not M_Solver.GetIsReady())
	{
		return true;
	}
	if (M_Solver.GetLegPoses().Num() != M_Solver.GetRig().Legs.Num())
	{
		// Never stood on the ground yet; it may have been born on a claw.
		PoseHanging(Output);
		return true;
	}
	PoseBody(Output);
	PoseLegs(Output);
	PoseLooseParts(Output);
	PoseSwelling(Output);
	PoseHanging(Output);
	return true;
}

void FPDLegsAnimProxy::PoseHanging(FPoseContext& Output) const
{
	using namespace PDLegsAnimProxyPrivate;
	if (M_HangShare <= 0.0)
	{
		return;
	}
	const FPDLegRig& Rig = M_Solver.GetRig();
	const FBoneContainer& Container = Output.Pose.GetBoneContainer();
	const double Share = FMath::SmoothStep(0.0, 1.0, M_HangShare);
	const auto BlendTo = [&Output, &Container, Share](const int32 Bone, const FTransform& Goal)
	{
		const FCompactPoseBoneIndex Index = Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bone));
		if (Index != INDEX_NONE)
		{
			Output.Pose[Index].BlendWith(Goal, Share);
		}
	};
	const auto GetHung = [this, &Rig](const int32 Bone, const FQuat& Turn)
	{
		const FPDRigBone& RigBone = Rig.Bones[Bone];
		FTransform Local = RigBone.Parent == INDEX_NONE ? RigBone.RestPose
			: RigBone.RestPose.GetRelativeTransform(Rig.Bones[RigBone.Parent].RestPose);
		Local.SetRotation(M_TurnFrames[Bone].FromComponent * Turn * M_TurnFrames[Bone].RestRotation);
		return Local;
	};
	BlendTo(Rig.Body, GetHung(Rig.Body, FQuat::Identity));
	for (int32 Leg = 0; Leg < Rig.Legs.Num(); ++Leg)
	{
		const FPDLeg& RigLeg = Rig.Legs[Leg];
		const FVector Root = Rig.Bones[RigLeg.Bones[0]].RestPose.GetLocation();
		const FVector Out = (Rig.Bones[RigLeg.Bones[1]].RestPose.GetLocation() - Root).GetSafeNormal2D();
		const FVector Inward = FVector::CrossProduct(FVector::UpVector, Out);
		// Each leg in its own time, the lower part after the upper.
		const double Time = M_WorldSeconds * (1.9 + 0.13 * Leg) + 1.7 * Leg + Rig.Bones.Num();
		BlendTo(RigLeg.Bones[0], GetHung(RigLeg.Bones[0], FQuat(Inward, DanglesRoot * FMath::Sin(Time))));
		BlendTo(RigLeg.Bones[1], GetHung(RigLeg.Bones[1], FQuat(Inward, HangFold + DanglesKnee * FMath::Sin(Time - 0.8))));
	}
}

void FPDLegsAnimProxy::PoseSwelling(FPoseContext& Output) const
{
	const FCompactPoseBoneIndex Index = M_SwellBone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE)
		: Output.Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(M_SwellBone));
	if (Index != INDEX_NONE)
	{
		Output.Pose[Index].SetScale3D(Output.Pose[Index].GetScale3D() * M_Swelling);
	}
}

void FPDLegsAnimProxy::PoseBody(FPoseContext& Output) const
{
	const FPDLegRig& Rig = M_Solver.GetRig();
	const FPDBodyPose& Body = M_Solver.GetBodyPose();
	const FCompactPoseBoneIndex Index =
		Output.Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(Rig.Body));
	if (Index == INDEX_NONE)
	{
		return;
	}
	const FTransform& Rest = Rig.Bones[Rig.Body].RestPose;
	FTransform Posed(Body.Rotation * Rest.GetRotation(), Body.ToComponent(Rest.GetLocation()), Rest.GetScale3D());
	if (M_Solver.GetIsDrawnElsewhere())
	{
		Posed = Posed * M_Solver.GetFrame().GetRelativeTransform(M_DrawnTransform);
	}
	const int32 Parent = Rig.Bones[Rig.Body].Parent;
	Output.Pose[Index] = Parent == INDEX_NONE ? Posed : Posed.GetRelativeTransform(Rig.Bones[Parent].RestPose);
}

void FPDLegsAnimProxy::PoseLegs(FPoseContext& Output) const
{
	const FPDLegRig& Rig = M_Solver.GetRig();
	for (int32 Leg = 0; Leg < Rig.Legs.Num(); ++Leg)
	{
		const FPDLeg& RigLeg = Rig.Legs[Leg];
		const FPDLeg::FPose& Pose = M_Solver.GetLegPoses()[Leg];
		SetRotation(Output, RigLeg.Bones[0], M_TurnFrames[RigLeg.Bones[0]].FromComponent * Pose.Rotations[0]);
		// The tip is stiff at the end of the last part and stays as it is.
		for (int32 Joint = 1; Joint < RigLeg.NumParts; ++Joint)
		{
			SetRotation(Output, RigLeg.Bones[Joint], Pose.Rotations[Joint - 1].Inverse() * Pose.Rotations[Joint]);
		}
	}
}

void FPDLegsAnimProxy::TurnBone(FPoseContext& Output, const int32 Bone, const FQuat& Turn) const
{
	const FTurnFrame& Frame = M_TurnFrames[Bone];
	SetRotation(Output, Bone, Frame.FromComponent * Turn * Frame.RestRotation);
}

void FPDLegsAnimProxy::PoseLooseParts(FPoseContext& Output) const
{
	const FPDLegRig& Rig = M_Solver.GetRig();
	const FPDLegsFringe& Fringe = M_Solver.GetFringe();
	for (int32 Hair = 0; Hair < Fringe.GetHairTurns().Num(); ++Hair)
	{
		TurnBone(Output, Rig.Fringe[Hair].Bone, Fringe.GetHairTurns()[Hair]);
	}
	for (int32 Bone = 0; Bone < Fringe.GetTailTurns().Num(); ++Bone)
	{
		TurnBone(Output, Rig.Tail[Bone], Fringe.GetTailTurns()[Bone]);
	}
	const FCompactPoseBoneIndex Sac = Rig.Tail.IsEmpty() ? FCompactPoseBoneIndex(INDEX_NONE)
		: Output.Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(Rig.Tail[0]));
	// A tail of one bone is a sac; a longer one is a real tail and keeps its size.
	if (Sac != INDEX_NONE && Rig.Tail.Num() == 1)
	{
		Output.Pose[Sac].SetScale3D(Output.Pose[Sac].GetScale3D() * Fringe.GetSacScale());
	}
	for (const FPDJaw& Jaw : Rig.Jaws)
	{
		TurnBone(Output, Jaw.Bone, FQuat(Jaw.Hinge, Fringe.GetJawOpening(Jaw)));
	}
	if (Rig.Head != INDEX_NONE)
	{
		TurnBone(Output, Rig.Head, Fringe.GetHeadTurn());
	}
}
