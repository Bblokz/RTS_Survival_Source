// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSDamageAttacker.h"

#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Weapons/BombComponent/BombActor/BombActor.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace RTSDamageAttackerPrivate
{
	TWeakObjectPtr<const UObject> GSource;

	/** @return The actor that carries the weapon, shell or bomb, which can still be a part of the unit. */
	AActor* FindCarrier(const UObject* const Source)
	{
		if (const AProjectile* const Projectile = Cast<AProjectile>(Source))
		{
			return FindCarrier(Projectile->GetFiringWeapon());
		}
		if (const ABombActor* const Bomb = Cast<ABombActor>(Source))
		{
			return Bomb->GetDroppingActor();
		}
		if (const UWeaponState* const Weapon = Cast<UWeaponState>(Source))
		{
			const UMeshComponent* const Mesh = Weapon->GetWeaponMeshComponent();
			return IsValid(Mesh) ? Mesh->GetOwner() : nullptr;
		}
		return const_cast<AActor*>(Cast<AActor>(Source));
	}

	/** @return What the actor is a part of: a turret belongs to its vehicle, a rifle to its soldier. */
	AActor* GetCarrierOf(const AActor& Part)
	{
		if (AActor* const Parent = Part.GetParentActor())
		{
			return Parent;
		}
		AActor* const Holder = Part.GetAttachParentActor();
		return IsValid(Holder) ? Holder : Part.GetOwner();
	}
}

AActor* RTSDamageAttacker::FindUnit(const UObject* const Source)
{
	// A unit has no more parts inside each other than this.
	constexpr int32 MaxDepth = 6;
	AActor* Unit = IsValid(Source) ? RTSDamageAttackerPrivate::FindCarrier(Source) : nullptr;
	for (int32 Depth = 0; Depth < MaxDepth && IsValid(Unit); ++Depth)
	{
		if (IsValid(Unit->FindComponentByClass<URTSComponent>()))
		{
			return Unit;
		}
		Unit = RTSDamageAttackerPrivate::GetCarrierOf(*Unit);
	}
	return nullptr;
}

AActor* RTSDamageAttacker::Get()
{
	return FindUnit(RTSDamageAttackerPrivate::GSource.Get());
}

FRTSDamageAttackerScope::FRTSDamageAttackerScope(const UObject* const Source)
	: M_Outer(RTSDamageAttackerPrivate::GSource)
{
	RTSDamageAttackerPrivate::GSource = Source;
}

FRTSDamageAttackerScope::~FRTSDamageAttackerScope()
{
	RTSDamageAttackerPrivate::GSource = M_Outer;
}
