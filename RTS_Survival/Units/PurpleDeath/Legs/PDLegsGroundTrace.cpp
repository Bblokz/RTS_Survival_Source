// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsGroundTrace.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace PDLegsGroundTracePrivate
{
	// Steeper is a wall, not a foothold.
	constexpr double SteepestGround = 0.45;
}

void FPDLegsGroundTrace::Read(const USkeletalMeshComponent& Mesh)
{
	const AActor* const Owner = Mesh.GetOwner();
	const UPrimitiveComponent* const Mover = IsValid(Owner) ? Cast<UPrimitiveComponent>(Owner->GetRootComponent()) : nullptr;
	const UPrimitiveComponent& Body = Mover ? *Mover : static_cast<const UPrimitiveComponent&>(Mesh);
	M_SolidChannel = Body.GetCollisionObjectType();
	M_SolidResponses = FCollisionResponseParams(Body.GetCollisionResponseToChannels());
	for (const ECollisionChannel UnitChannel : {COLLISION_OBJ_PLAYER, COLLISION_OBJ_ENEMY, COLLISION_OBJ_ENEMY_HULL,
		ECC_Pawn, ECC_PhysicsBody, ECC_Vehicle, ECC_Destructible})
	{
		M_SolidResponses.CollisionResponse.SetResponse(UnitChannel, ECR_Ignore);
	}
}

bool FPDLegsGroundTrace::Trace(
	const UWorld& World, const AActor* Owner, const FVector& From, const FVector& To, FVector& OutGround) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PurpleDeathFoothold), false, Owner);
	FHitResult Hit;
	const bool bHitSolid = World.LineTraceSingleByChannel(
		Hit, From, To, M_SolidChannel, Params, M_SolidResponses);
	if (bHitSolid && not Hit.bStartPenetrating && Hit.ImpactNormal.Z > PDLegsGroundTracePrivate::SteepestGround)
	{
		OutGround = Hit.ImpactPoint;
		return true;
	}
	// Beside a wall or under a roof the first ray says nothing about the ground.
	const bool bHitLandscape = World.LineTraceSingleByChannel(
		Hit, From, To, COLLISION_TRACE_LANDSCAPE, Params);
	OutGround = Hit.ImpactPoint;
	return bHitLandscape && not Hit.bStartPenetrating;
}
