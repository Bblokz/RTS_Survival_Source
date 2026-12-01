// Copyright (C) Bas Blokzijl - All rights reserved.

// Editor-only: RTS.GrenadePreview.BakeThrowStance [MontageFraction] bakes the soldier of the move preview stances in
// the pose of the grenade throw montage into SM_Stance_GrenadeThrow, which the grenade throw preview stands on the
// spots a squad would throw from. Without a fraction it only logs the throwing hand per sampled frame.

#if WITH_EDITOR

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AttributesRuntime.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Units/Ragdoll/Tests/CorpsePoseBaker.h"

namespace GrenadeThrowStanceBakePrivate
{
	// The same soldier the move preview stance meshes were made from.
	const TCHAR* SoldierMeshPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/PostApocalyptic/Mesh/SK_PostApoSoldier.SK_PostApoSoldier");
	// Misc_Grenade of AnimBp_SquadUnit: the montage squad units play when they throw.
	const TCHAR* ThrowMontagePath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/Grenade/Montage_EquipAndThrowGrenade.Montage_EquipAndThrowGrenade");
	// The flat material every move preview stance mesh shows.
	const TCHAR* StanceMaterialPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Stances/MI_NoCover.MI_NoCover");
	const TCHAR* BakedMeshPackage = TEXT("/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Stances/SM_Stance_GrenadeThrow");

	const FName ThrowingHandBone(TEXT("hand_r"));
	const FName RootBone(TEXT("root"));
	constexpr int32 LoggedSampleCount = 40;

	struct FBakeAssets
	{
		USkeletalMesh* SoldierMesh = nullptr;
		UAnimMontage* ThrowMontage = nullptr;
		UMaterialInterface* StanceMaterial = nullptr;
	};

	bool LoadBakeAssets(FBakeAssets& OutAssets)
	{
		OutAssets.SoldierMesh = LoadObject<USkeletalMesh>(nullptr, SoldierMeshPath);
		OutAssets.ThrowMontage = LoadObject<UAnimMontage>(nullptr, ThrowMontagePath);
		OutAssets.StanceMaterial = LoadObject<UMaterialInterface>(nullptr, StanceMaterialPath);
		if (OutAssets.SoldierMesh && OutAssets.ThrowMontage && OutAssets.StanceMaterial)
		{
			return true;
		}
		UE_LOG(LogTemp, Error, TEXT("GRENADESTANCE missing asset: mesh %d montage %d material %d"),
		       OutAssets.SoldierMesh != nullptr, OutAssets.ThrowMontage != nullptr, OutAssets.StanceMaterial != nullptr);
		return false;
	}

	/**
	 * @brief Evaluates the montage's first slot at a time into component-space bone transforms of the mesh.
	 * @return False when the montage has nothing playing at that time.
	 */
	bool GetComponentSpacePose(const FBakeAssets& Assets, const float MontageTime,
	                           TArray<FTransform>& OutComponentSpace)
	{
		const USkeletalMesh& SoldierMesh = *Assets.SoldierMesh;
		const int32 BoneCount = SoldierMesh.GetRefSkeleton().GetNum();
		if (Assets.ThrowMontage->SlotAnimTracks.IsEmpty())
		{
			return false;
		}
		const FAnimSegment* Segment = Assets.ThrowMontage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(MontageTime);
		float PositionInAnim = 0.f;
		UAnimSequenceBase* Animation = Segment ? Segment->GetAnimationData(MontageTime, PositionInAnim) : nullptr;
		if (Animation == nullptr)
		{
			return false;
		}

		TArray<FBoneIndexType> RequiredBones;
		for (int32 BoneIndex = 0; BoneIndex < BoneCount; ++BoneIndex)
		{
			RequiredBones.Add(static_cast<FBoneIndexType>(BoneIndex));
		}
		FMemMark Mark(FMemStack::Get());
		FBoneContainer BoneContainer(RequiredBones, UE::Anim::FCurveFilterSettings(), *Assets.SoldierMesh);
		FCompactPose Pose;
		Pose.SetBoneContainer(&BoneContainer);
		FBlendedCurve Curve;
		Curve.InitFrom(BoneContainer);
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData PoseData(Pose, Curve, Attributes);
		Animation->GetAnimationPose(PoseData, FAnimExtractContext(static_cast<double>(PositionInAnim)));

		FCSPose<FCompactPose> ComponentSpacePose;
		ComponentSpacePose.InitPose(Pose);
		OutComponentSpace.Init(FTransform::Identity, BoneCount);
		for (const FCompactPoseBoneIndex PoseIndex : Pose.ForEachBoneIndex())
		{
			const int32 MeshIndex = BoneContainer.MakeMeshPoseIndex(PoseIndex).GetInt();
			if (OutComponentSpace.IsValidIndex(MeshIndex))
			{
				OutComponentSpace[MeshIndex] = ComponentSpacePose.GetComponentSpaceTransform(PoseIndex);
			}
		}
		return true;
	}

	FVector GetBoneLocation(const FBakeAssets& Assets, const TArray<FTransform>& ComponentSpace, const FName BoneName)
	{
		const int32 BoneIndex = Assets.SoldierMesh->GetRefSkeleton().FindBoneIndex(BoneName);
		return ComponentSpace.IsValidIndex(BoneIndex) ? ComponentSpace[BoneIndex].GetLocation() : FVector::ZeroVector;
	}

	// Prints the throwing hand per frame, so the frame that reads best as a throw can be picked.
	void LogThrowingHand(const FBakeAssets& Assets)
	{
		const float MontageLength = Assets.ThrowMontage->GetPlayLength();
		for (int32 SampleIndex = 0; SampleIndex <= LoggedSampleCount; ++SampleIndex)
		{
			const float Fraction = static_cast<float>(SampleIndex) / LoggedSampleCount;
			TArray<FTransform> ComponentSpace;
			if (not GetComponentSpacePose(Assets, Fraction * MontageLength, ComponentSpace))
			{
				continue;
			}
			const FVector Hand = GetBoneLocation(Assets, ComponentSpace, ThrowingHandBone);
			const FVector Root = GetBoneLocation(Assets, ComponentSpace, RootBone);
			UE_LOG(LogTemp, Display, TEXT("GRENADESTANCE fraction %.3f hand_r %s root %s"), Fraction, *Hand.ToString(),
			       *Root.ToString());
		}
	}

	void BakeThrowStance(const FBakeAssets& Assets, const float MontageFraction)
	{
		const float MontageTime = FMath::Clamp(MontageFraction, 0.f, 1.f) * Assets.ThrowMontage->GetPlayLength();
		TArray<FTransform> ComponentSpace;
		if (not GetComponentSpacePose(Assets, MontageTime, ComponentSpace))
		{
			UE_LOG(LogTemp, Error, TEXT("GRENADESTANCE no pose at montage time %.3f"), MontageTime);
			return;
		}
		// Never registered: the baker skins on the CPU from the component-space transforms written here.
		USkeletalMeshComponent* PosedSoldier = NewObject<USkeletalMeshComponent>(GetTransientPackage());
		PosedSoldier->SetSkeletalMeshAsset(Assets.SoldierMesh);
		// Double buffered, the baker would read the other, empty buffer and collapse every bone onto the origin.
		PosedSoldier->SetComponentSpaceTransformsDoubleBuffering(false);
		PosedSoldier->GetEditableComponentSpaceTransforms() = ComponentSpace;
		for (int32 MaterialIndex = 0; MaterialIndex < Assets.SoldierMesh->GetMaterials().Num(); ++MaterialIndex)
		{
			PosedSoldier->SetMaterial(MaterialIndex, Assets.StanceMaterial);
		}
		// The feet stand on the origin, like the other stance meshes, wherever the animation moved the root.
		const FVector Root = GetBoneLocation(Assets, ComponentSpace, RootBone);
		const FVector Pivot(Root.X, Root.Y, 0.f);
		const FCorpsePoseBakeResult Result = CorpsePoseBaker::BakeAndSave(PosedSoldier, Pivot, BakedMeshPackage);
		UE_LOG(LogTemp, Display, TEXT("GRENADESTANCE baked fraction %.3f: triangles %d lowest z %.1f saved %d bounds %s"),
		       MontageFraction, Result.Triangles, Result.LowestZ, Result.bSaved,
		       Result.Mesh ? *Result.Mesh->GetBoundingBox().ToString() : TEXT("none"));
	}

	void RunBakeCommand(const TArray<FString>& Arguments)
	{
		FBakeAssets Assets;
		if (not LoadBakeAssets(Assets))
		{
			return;
		}
		LogThrowingHand(Assets);
		if (Arguments.IsEmpty())
		{
			return;
		}
		BakeThrowStance(Assets, FCString::Atof(*Arguments[0]));
	}

	FAutoConsoleCommand BakeThrowStanceCommand(
		TEXT("RTS.GrenadePreview.BakeThrowStance"),
		TEXT("Logs the throwing hand per frame of the grenade throw montage; with a montage fraction (0-1) also bakes "
			"SM_Stance_GrenadeThrow in that frame's pose for the grenade throw preview."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RunBakeCommand));
}

#endif
