// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TowedWheelProbe.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TowPhysics/TowedCarriageComponent.h"
#include "RTS_Survival/Units/TeamWeapons/TowPhysics/TowedCarriageData.h"

namespace TowedWheelProbePrivate
{
	constexpr float SlopeProbe = 15.f;

	/** @return Distance of the tyre to the ground plane under the middle of the wheel; false without ground. */
	bool TryGetTyreGap(const ATeamWeapon& Gun, const FVector& Centre, const float Radius, float& OutGap)
	{
		float Middle = 0.f;
		float Front = 0.f;
		float Back = 0.f;
		float Right = 0.f;
		float Left = 0.f;
		if (not Gun.TryGetGroundHeightAt(Centre, Middle)
			|| not Gun.TryGetGroundHeightAt(Centre + FVector(SlopeProbe, 0.0, 0.0), Front)
			|| not Gun.TryGetGroundHeightAt(Centre - FVector(SlopeProbe, 0.0, 0.0), Back)
			|| not Gun.TryGetGroundHeightAt(Centre + FVector(0.0, SlopeProbe, 0.0), Right)
			|| not Gun.TryGetGroundHeightAt(Centre - FVector(0.0, SlopeProbe, 0.0), Left))
		{
			return false;
		}
		const FVector Normal = FVector(Back - Front, Left - Right, 2.0 * SlopeProbe).GetSafeNormal();
		OutGap = static_cast<float>((Centre.Z - Middle) * Normal.Z) - Radius;
		return true;
	}

	float GetPercentile(TArray<float> Values, const float Part)
	{
		if (Values.IsEmpty())
		{
			return 0.f;
		}
		Values.Sort();
		return Values[FMath::Clamp(FMath::FloorToInt(Part * Values.Num()), 0, Values.Num() - 1)];
	}
}

void FTowedWheelProbe::Sample(const ATeamWeapon& Gun, USkeletalMeshComponent& GunMesh)
{
	using namespace TowedWheelProbePrivate;
	const UTowedCarriageComponent* const Carriage = Gun.GetTowedCarriage();
	USkinnedMeshComponent& Mesh = IsValid(Carriage) ? *Carriage->GetWheelMesh() : static_cast<USkinnedMeshComponent&>(GunMesh);
	const USkeletalMesh* const SkeletalMesh = Cast<USkeletalMesh>(Mesh.GetSkinnedAsset());
	const UTowedCarriageData* const Data = UTowedCarriageData::FindOn(SkeletalMesh);
	if (not Data)
	{
		return;
	}
	// Without this the wheels of a gun that nobody looks at are not posed at all.
	Mesh.VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh.bEnableUpdateRateOptimizations = false;
	const bool bHasLast = M_LastWheels.Num() == Data->Layout.Axles.Num() * 2;
	M_LastWheels.SetNum(Data->Layout.Axles.Num() * 2);
	const FQuat GunRotation = Gun.GetActorQuat();
	for (int32 WheelIndex = 0; WheelIndex < M_LastWheels.Num(); ++WheelIndex)
	{
		const FTowedCarriageAxle& Axle = Data->Layout.Axles[WheelIndex / 2];
		const bool bIsLeft = WheelIndex % 2 == 0;
		const int32 BoneIndex = SkeletalMesh->GetRefSkeleton().FindBoneIndex(bIsLeft ? Axle.LeftBone : Axle.RightBone);
		if (BoneIndex == INDEX_NONE)
		{
			continue;
		}
		const FTransform& Rest = bIsLeft ? Axle.LeftBonePose : Axle.RightBonePose;
		const FTransform Bone = Mesh.GetBoneTransform(BoneIndex);
		const FVector Centre = Bone.TransformPosition(Rest.InverseTransformPosition(bIsLeft ? Axle.LeftCentre : Axle.RightCentre));
		const FVector Spoke = GunRotation.UnrotateVector(
			Bone.GetRotation().RotateVector(Rest.GetRotation().UnrotateVector(FVector::ForwardVector)));
		const double Angle = FMath::Atan2(-Spoke.Z, Spoke.X);
		const float Radius = Axle.Radius * static_cast<float>(Mesh.GetComponentScale().X);
		FWheelMemory& Last = M_LastWheels[WheelIndex];
		if (bHasLast)
		{
			const double Wanted = FVector::DotProduct(Centre - Last.Centre, GunRotation.GetForwardVector()) / Radius;
			// Seen as a share of the way: turning back counts against it.
			M_WantedAngle += FMath::Abs(Wanted);
			M_TurnedAngle += FMath::FindDeltaAngleRadians(Last.Angle, Angle) * (Wanted < 0.0 ? -1.0 : 1.0);
		}
		Last.Centre = Centre;
		Last.Angle = Angle;
		float Gap = 0.f;
		if (Axle.bCarriesWeight && TryGetTyreGap(Gun, Centre, Radius + Axle.TrackThickness * static_cast<float>(Mesh.GetComponentScale().X), Gap))
		{
			M_Gaps.Add(Gap);
		}
	}
	const FVector Step = Gun.GetActorLocation() - M_LastLocation;
	if (++M_NumFrames > 2)
	{
		M_Jolts.Add(static_cast<float>((Step - M_LastStep).Size()));
	}
	M_LastStep = Step;
	M_LastLocation = Gun.GetActorLocation();
}

float FTowedWheelProbe::GetShareOffGround(const float MaxGapCm) const
{
	int32 NumOff = 0;
	for (const float Gap : M_Gaps)
	{
		NumOff += FMath::Abs(Gap) > MaxGapCm ? 1 : 0;
	}
	return M_Gaps.IsEmpty() ? 0.f : static_cast<float>(NumOff) / M_Gaps.Num();
}

float FTowedWheelProbe::GetRolledShare() const
{
	return M_WantedAngle > UE_DOUBLE_SMALL_NUMBER ? static_cast<float>(M_TurnedAngle / M_WantedAngle) : 1.f;
}

float FTowedWheelProbe::GetLargestJoltCm() const
{
	return M_Jolts.IsEmpty() ? 0.f : FMath::Max(M_Jolts);
}

FString FTowedWheelProbe::Describe() const
{
	using namespace TowedWheelProbePrivate;
	if (not GetHasSamples())
	{
		return FString();
	}
	return FString::Printf(
		TEXT("tyre_gap_cm[p5=%.1f p50=%.1f p95=%.1f worst=%.1f/%.1f] off_ground_5cm=%.1f%% rolled=%.2f jolt_cm[p95=%.1f max=%.1f] n=%d"),
		GetPercentile(M_Gaps, 0.05f), GetPercentile(M_Gaps, 0.5f), GetPercentile(M_Gaps, 0.95f), FMath::Min(M_Gaps),
		FMath::Max(M_Gaps), GetShareOffGround(5.f) * 100.f, GetRolledShare(), GetPercentile(M_Jolts, 0.95f),
		GetLargestJoltCm(), M_Gaps.Num());
}
