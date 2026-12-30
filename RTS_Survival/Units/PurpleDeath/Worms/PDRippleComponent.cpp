// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDRippleComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace PDRippleComponentStatics
{
	constexpr float TraceUp = 600.f;
	constexpr float TraceDown = 1000.f;
	// A flat mound would flicker in the ground.
	constexpr float LeastHeight = 0.02f;

	constexpr int32 StonesPerMound = 3;
	constexpr float StoneYaw = 137.f;
	constexpr float StoneNear = 35.f;
	constexpr float StoneFar = 105.f;
	constexpr float StoneLift = 42.f;
	// Before and after it lies this deep, where nobody sees it.
	constexpr float StoneDepth = 40.f;
	constexpr float StoneTilt = 35.f;
}

UPDRippleComponent::UPDRippleComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetupLoose(*this);
}

void UPDRippleComponent::SetupLoose(UInstancedStaticMeshComponent& Part)
{
	Part.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part.SetGenerateOverlapEvents(false);
	Part.SetCanEverAffectNavigation(false);
	Part.SetUsingAbsoluteLocation(true);
	Part.SetUsingAbsoluteRotation(true);
	Part.SetUsingAbsoluteScale(true);
}

void UPDRippleComponent::SetLook(UStaticMesh* const Mound, const FVector& MoundScale,
                                 UInstancedStaticMeshComponent* const Stones)
{
	SetStaticMesh(Mound);
	M_MoundScale = MoundScale;
	M_Stones = Stones;
}

void UPDRippleComponent::SetPushes(const bool bPushes)
{
	bM_Pushes = bPushes;
	SetComponentTickEnabled(true);
}

bool UPDRippleComponent::FindGround(FVector& OutPlace) const
{
	using namespace PDRippleComponentStatics;
	const UWorld* const World = GetWorld();
	const AActor* const Owner = GetOwner();
	if (not IsValid(World) || not IsValid(Owner))
	{
		return false;
	}
	const FVector Place = M_Head.Get(Owner->GetActorLocation());
	FHitResult Hit;
	const FCollisionQueryParams Params(FName(TEXT("PDRipple")), false, Owner);
	const bool bHasGround = World->LineTraceSingleByChannel(Hit, Place + FVector::UpVector * TraceUp,
		Place - FVector::UpVector * TraceDown, COLLISION_TRACE_LANDSCAPE, Params);
	OutPlace = bHasGround ? FVector(Hit.ImpactPoint) : Place;
	return true;
}

void UPDRippleComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                       FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FVector Ground = FVector::ZeroVector;
	if (not FindGround(Ground))
	{
		return;
	}
	M_Ripple.Update(Ground, bM_Pushes, DeltaTime);
	DrawMounds();
	DrawStones();
	if (not bM_Pushes && M_Ripple.GetMounds().IsEmpty())
	{
		SetComponentTickEnabled(false);
	}
}

void UPDRippleComponent::DrawMounds()
{
	TArray<FTransform> Places;
	Places.Reserve(M_Ripple.GetMounds().Num());
	for (const FPDRipple::FMound& Mound : M_Ripple.GetMounds())
	{
		const float Height = FMath::Max(Mound.Height, PDRippleComponentStatics::LeastHeight);
		Places.Emplace(FRotator(0.f, Mound.Yaw, 0.f), Mound.Place,
			M_MoundScale * FVector(Mound.Size, Mound.Size, Mound.Size * Height));
	}
	Draw(*this, Places);
}

void UPDRippleComponent::DrawStones() const
{
	using namespace PDRippleComponentStatics;
	if (not M_Stones.IsValid() || not IsValid(M_Stones->GetStaticMesh()))
	{
		return;
	}
	TArray<FTransform> Places;
	Places.Reserve(M_Ripple.GetMounds().Num() * StonesPerMound);
	for (const FPDRipple::FMound& Mound : M_Ripple.GetMounds())
	{
		for (int32 Stone = 0; Stone < StonesPerMound; ++Stone)
		{
			// Its yaw is different for every mound, so everything that follows from it is too.
			const float Chance = FMath::Frac((Mound.Yaw + Stone * StoneYaw) * UE_GOLDEN_RATIO);
			const FVector Out = FRotator(0.f, Mound.Yaw + Stone * StoneYaw, 0.f).Vector();
			const float Reach = FMath::Lerp(StoneNear, StoneFar, Chance);
			// The nearer to the middle of the mound, the higher it is lifted.
			const float Lift = StoneLift * (1.f - 0.6f * Chance) * Mound.Height - StoneDepth * (1.f - Mound.Height);
			Places.Emplace(FRotator(StoneTilt * Mound.Height * (1.f - Chance), Mound.Yaw + 90.f * Stone, 40.f * Chance),
				Mound.Place + Out * Reach * Mound.Size + FVector::UpVector * Lift, FVector(FMath::Lerp(0.7f, 1.2f, Chance)));
		}
	}
	Draw(*M_Stones, Places);
}

void UPDRippleComponent::Draw(UInstancedStaticMeshComponent& Part, const TArray<FTransform>& Places)
{
	constexpr bool bWorldSpace = true;
	constexpr bool bMarkRenderStateDirty = true;
	constexpr bool bTeleport = true;
	while (Part.GetInstanceCount() > Places.Num())
	{
		Part.RemoveInstance(Part.GetInstanceCount() - 1);
	}
	const int32 NumOld = Part.GetInstanceCount();
	if (NumOld > 0)
	{
		const TArray<FTransform> Old(Places.GetData(), NumOld);
		Part.BatchUpdateInstancesTransforms(0, Old, bWorldSpace, bMarkRenderStateDirty, bTeleport);
	}
	for (int32 Index = NumOld; Index < Places.Num(); ++Index)
	{
		Part.AddInstance(Places[Index], bWorldSpace);
	}
}
