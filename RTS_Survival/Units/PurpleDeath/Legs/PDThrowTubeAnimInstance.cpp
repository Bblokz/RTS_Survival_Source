// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDThrowTubeAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"

namespace PDThrowTubePrivate
{
	const FName TurretBone(TEXT("B_Turret"));
	const FName GunBone(TEXT("B_Gun"));
	const FName BarrelBone(TEXT("B_Barrel"));
	// The mouth swells while it is drawn in and gets narrow when it snaps out.
	constexpr double Swelling = 0.13;

	/** Turns and moves the three bones of the tube on a worker thread. All axes are those of the mesh. */
	struct FTubeProxy : public FAnimInstanceProxy
	{
		explicit FTubeProxy(UAnimInstance* Instance)
			: FAnimInstanceProxy(Instance)
		{
		}

	protected:
		virtual void PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds) override
		{
			FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
			const UPDThrowTubeAnimInstance& Tube = *CastChecked<UPDThrowTubeAnimInstance>(InAnimInstance);
			M_Yaw = Tube.GetCurrentYawAngle();
			M_ModelledPitch = Tube.ModelledPitch;
			M_Raised = Tube.GetCurrentPitchAngle() - Tube.ModelledPitch;
			M_Travel = Tube.GetThrow().GetTravel();
			M_DrawnIn = Tube.DrawnIn;
		}

		virtual bool Evaluate(FPoseContext& Output) override
		{
			Output.ResetToRefPose();
			if (FTransform* const Turret = FindBone(Output, TurretBone))
			{
				Turret->SetRotation(FRotator(0.0, M_Yaw, 0.0).Quaternion() * Turret->GetRotation());
			}
			if (FTransform* const Gun = FindBone(Output, GunBone))
			{
				Gun->SetRotation(FRotator(M_Raised, 0.0, 0.0).Quaternion() * Gun->GetRotation());
			}
			if (FTransform* const Barrel = FindBone(Output, BarrelBone))
			{
				const FQuat Along = FRotator(M_ModelledPitch, 0.0, 0.0).Quaternion();
				Barrel->AddToTranslation(Along.GetForwardVector() * (M_DrawnIn * M_Travel));
				// Scale works along the axes of the bone, so it is spread evenly instead of only across the tube.
				Barrel->SetScale3D(FVector(1.0 - Swelling * M_Travel));
			}
			return true;
		}

	private:
		double M_Yaw = 0.0;
		double M_Raised = 0.0;
		double M_ModelledPitch = 0.0;
		double M_Travel = 0.0;
		double M_DrawnIn = 0.0;

		static FTransform* FindBone(FPoseContext& Output, const FName Name)
		{
			const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
			const int32 Bone = Bones.GetPoseBoneIndexForBoneName(Name);
			const FCompactPoseBoneIndex Index = Bone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE)
				: Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bone));
			return Index == INDEX_NONE ? nullptr : &Output.Pose[Index];
		}
	};
}

UPDThrowTubeAnimInstance::UPDThrowTubeAnimInstance()
{
	Yaw = 0.f;
	Pitch = ModelledPitch;
}

void UPDThrowTubeAnimInstance::PlayThrow(const float Seconds)
{
	M_Throw.Start(Seconds);
}

void UPDThrowTubeAnimInstance::NativeUpdateAnimation(const float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	M_Throw.Update(DeltaSeconds);
}

FAnimInstanceProxy* UPDThrowTubeAnimInstance::CreateAnimInstanceProxy()
{
	return new PDThrowTubePrivate::FTubeProxy(this);
}
