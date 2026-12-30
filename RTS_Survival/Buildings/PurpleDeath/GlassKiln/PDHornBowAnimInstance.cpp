// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHornBowAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"

namespace PDHornBowAnimPrivate
{
	const FName BeamBone(TEXT("Beam"));
	const FName NockBone(TEXT("Nock"));
	const FName SpineBone(TEXT("Spine"));
	const FName PullBone(TEXT("MidPull"));

	/** The names of one side and where it lies: +1 = the +Y side. */
	struct FSide
	{
		FName Horn;
		FName End;
		FName Mid;
		double Sign;
	};

	const FSide Sides[] = {{TEXT("HornA"), TEXT("EndA"), TEXT("MidA"), 1.0}, {TEXT("HornB"), TEXT("EndB"), TEXT("MidB"), -1.0}};

	constexpr double ShakeCm = 26.0;
	// What hangs down when it sleeps; a fallen bow hangs FallenDroop times as low.
	constexpr double HornSagDegrees = 9.0;
	constexpr double BeamSagDegrees = 5.0;
	constexpr double BeamRollDegrees = 3.0;
	constexpr double CordSagCm = 70.0;
	// The pulling muscle gets this much thicker when it is short.
	constexpr double MuscleSwelling = 0.5;
	// A bone of size 0 breaks the normals.
	constexpr double SmallestSpine = 0.002;

	/** Moves the bones on a worker thread. All axes are those of the mesh, since no bone is turned in the reference pose. */
	struct FBowProxy : public FAnimInstanceProxy
	{
		explicit FBowProxy(UAnimInstance* Instance)
			: FAnimInstanceProxy(Instance)
		{
		}

	protected:
		virtual void PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds) override
		{
			FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
			const UPDHornBowAnimInstance& Bow = *CastChecked<UPDHornBowAnimInstance>(InAnimInstance);
			M_Pose = Bow.GetPose();
			M_Pitch = Bow.GetCurrentPitchAngle();
			M_DrawLength = Bow.DrawLength;
			M_HornSwing = Bow.HornSwing;
		}

		virtual bool Evaluate(FPoseContext& Output) override
		{
			Output.ResetToRefPose();
			FTransform* const Beam = FindBone(Output, BeamBone);
			FTransform* const Nock = FindBone(Output, NockBone);
			FTransform* const Spine = FindBone(Output, SpineBone);
			FTransform* const Pull = FindBone(Output, PullBone);
			if (not Beam || not Nock || not Spine || not Pull)
			{
				return true;
			}
			Beam->SetRotation(FRotator(M_Pitch + M_Pose.Kick - BeamSagDegrees * M_Pose.Droop, 0.0,
			                           BeamRollDegrees * M_Pose.Droop).Quaternion());
			const FVector Sag(0.0, 0.0, -CordSagCm * M_Pose.Droop);
			// Half of what a middle bone moves is seen in the middle of its cord, which hangs from the horns to the nock.
			const FVector NockMove = FVector(-M_DrawLength * M_Pose.Draw, 0.0, 0.0) + Sag * 0.5;
			Nock->AddToTranslation(NockMove);
			for (const FSide& Side : Sides)
			{
				MoveSide(Output, Side, NockMove, Sag);
			}
			// The other end of the muscle is grown to the beam.
			Pull->AddToTranslation(NockMove * 0.5 + FVector(0.0, 0.0, ShakeCm * M_Pose.Shake * 0.5));
			const double Thick = 1.0 + MuscleSwelling * FMath::Clamp(M_Pose.Draw, 0.0, 1.0);
			Pull->SetScale3D(FVector(1.0, Thick, Thick));
			GrowSpine(*Spine);
			return true;
		}

	private:
		FPDHornBowPose M_Pose;
		double M_Pitch = 0.0;
		double M_DrawLength = 0.0;
		double M_HornSwing = 0.0;

		void MoveSide(FPoseContext& Output, const FSide& Side, const FVector& NockMove, const FVector& Sag) const
		{
			FTransform* const Horn = FindBone(Output, Side.Horn);
			FTransform* const End = FindBone(Output, Side.End);
			FTransform* const Mid = FindBone(Output, Side.Mid);
			if (not Horn || not End || not Mid)
			{
				return;
			}
			const FQuat Swing = FRotator(0.0, Side.Sign * M_HornSwing * M_Pose.Draw, Side.Sign * HornSagDegrees * M_Pose.Droop).Quaternion();
			Horn->SetRotation(Swing);
			// The cord hangs on the tip but does not turn with the horn.
			End->SetRotation(Swing.Inverse());
			const FVector TipMove = Swing.RotateVector(End->GetTranslation()) - End->GetTranslation();
			const FVector Shake(0.0, 0.0, Side.Sign * ShakeCm * M_Pose.Shake);
			Mid->AddToTranslation((TipMove + NockMove) * 0.5 + Shake + Sag);
		}

		void GrowSpine(FTransform& Spine) const
		{
			const double Length = FMath::Max(static_cast<double>(M_Pose.Spine), SmallestSpine);
			// A young spine is slender: it first gets long, then thick.
			const double Thick = FMath::Max(FMath::Lerp(0.3, 1.0, Length) * FMath::Min(Length * 8.0, 1.0), SmallestSpine);
			Spine.SetScale3D(FVector(Length, Thick, Thick));
		}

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

FAnimInstanceProxy* UPDHornBowAnimInstance::CreateAnimInstanceProxy()
{
	return new PDHornBowAnimPrivate::FBowProxy(this);
}

UPDHornBowFallenAnimInstance::UPDHornBowFallenAnimInstance()
{
	M_Pose.Droop = FPDHornBowMotion::FallenDroop;
}
