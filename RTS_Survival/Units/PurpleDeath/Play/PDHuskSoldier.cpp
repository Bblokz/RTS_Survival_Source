// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHuskSoldier.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDHuskSoldierStatics
{
	// The parts that show the glass head; the ribs round it are of the flesh and stay, like a broken cage.
	const FName GlassSlot(TEXT("Glass"));
	// The growth stands out from the soldier whose bounds it uses.
	constexpr float BoundsScale = 1.4f;
}

APDHuskSoldier::APDHuskSoldier(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void APDHuskSoldier::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PostInitializeComponents_PutGrowthOn();
}

void APDHuskSoldier::PostInitializeComponents_PutGrowthOn()
{
	USkeletalMeshComponent* const Body = GetMesh();
	if (not IsValid(Growth) || not IsValid(Body))
	{
		RTSFunctionLibrary::ReportError("A husk soldier misses its growth or its body: " + GetName());
		return;
	}
	M_Growth = NewObject<USkeletalMeshComponent>(this, TEXT("HuskGrowth"));
	M_Growth->SetupAttachment(Body);
	M_Growth->SetSkeletalMeshAsset(Growth);
	M_Growth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Growth->SetGenerateOverlapEvents(false);
	M_Growth->SetCanEverAffectNavigation(false);
	// Follows the clips and the ragdoll alike, also when the body flies away from where the soldier stood.
	M_Growth->bUseBoundsFromLeaderPoseComponent = true;
	M_Growth->SetBoundsScale(PDHuskSoldierStatics::BoundsScale);
	M_Growth->RegisterComponent();
	M_Growth->SetLeaderPoseComponent(Body);
}

bool APDHuskSoldier::GetWearsGrowth() const
{
	return IsValid(M_Growth) && M_Growth->LeaderPoseComponent.Get() == GetMesh();
}

void APDHuskSoldier::UnitDies(const ERTSDeathType DeathType)
{
	const bool bDiesNow = IsUnitAlive() && not FRTSNetRole::GetIsConnectedClient(*this);
	Super::UnitDies(DeathType);
	if (bDiesNow && DeathType != ERTSDeathType::Scavenging)
	{
		BurstHead();
	}
}

void APDHuskSoldier::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float LateSeconds)
{
	const bool bDiesNow = IsUnitAlive();
	Super::NetCopy_PlayDeath(Look, LateSeconds);
	if (bDiesNow && not IsUnitAlive())
	{
		BurstHead();
	}
}

void APDHuskSoldier::BurstHead()
{
	if (bM_HasHeadBurst || not IsValid(M_Growth))
	{
		return;
	}
	bM_HasHeadBurst = true;
	const FVector Head = GetHeadLocation();
	HideGlass();
	if (IsHidden())
	{
		// In the fog of war, or consumed: nobody sees or hears it.
		return;
	}
	HeadBurst.SpawnVfxAtLocation(this, Head);
	HeadBurst.PlaySfxAtLocation(this, Head);
}

FVector APDHuskSoldier::GetHeadLocation() const
{
	const FReferenceSkeleton& Bones = Growth->GetRefSkeleton();
	int32 Bone = Bones.FindBoneIndex(HeadBone);
	if (Bone == INDEX_NONE)
	{
		return GetActorLocation();
	}
	const TArray<FTransform>& Rest = Bones.GetRefBonePose();
	FTransform InMesh = Rest[Bone];
	while ((Bone = Bones.GetParentIndex(Bone)) != INDEX_NONE)
	{
		InMesh *= Rest[Bone];
	}
	return GetMesh()->GetSocketTransform(HeadBone).TransformPosition(InMesh.InverseTransformPosition(HeadCenter));
}

void APDHuskSoldier::HideGlass() const
{
	const FSkeletalMeshRenderData* const RenderData = Growth->GetResourceForRendering();
	const int32 GlassMaterial = M_Growth->GetMaterialIndex(PDHuskSoldierStatics::GlassSlot);
	if (RenderData == nullptr || GlassMaterial == INDEX_NONE)
	{
		return;
	}
	for (int32 Lod = 0; Lod < RenderData->LODRenderData.Num(); ++Lod)
	{
		const int32 GlassSection = RenderData->LODRenderData[Lod].RenderSections.IndexOfByPredicate(
			[GlassMaterial](const FSkelMeshRenderSection& Section)
			{
				return Section.MaterialIndex == GlassMaterial;
			});
		constexpr bool bShow = false;
		if (GlassSection != INDEX_NONE)
		{
			M_Growth->ShowMaterialSection(GlassMaterial, GlassSection, bShow, Lod);
		}
	}
}
