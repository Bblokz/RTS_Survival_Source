// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_ChargeHold.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"

namespace PDAbilityChargeHoldStatics
{
	void SetAnchored(ATankMaster& Vehicle, const bool bIsAnchored)
	{
		const ATrackedTankMaster* const Tracked = Cast<ATrackedTankMaster>(&Vehicle);
		UTrackPhysicsMovement* const Movement = IsValid(Tracked) ? Tracked->GetTrackPhysicsMovement() : nullptr;
		if (IsValid(Movement))
		{
			Movement->SetIsAnchored(bIsAnchored);
		}
	}

	void StopBodyMoving(USkeletalMeshComponent& Mesh)
	{
		if (Mesh.IsSimulatingPhysics())
		{
			Mesh.SetPhysicsLinearVelocity(FVector::ZeroVector);
			Mesh.SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
		// Else the crush check could take a hull that is put in place for one that still drives.
		Mesh.ComponentVelocity = FVector::ZeroVector;
	}
}

void FPDRamVehicleHold::Take(ATankMaster& Vehicle, UObject& Source)
{
	if (GetIsHolding())
	{
		return;
	}
	M_Vehicle = &Vehicle;
	M_Source = &Source;
	Take_StopOrdersAndWeapons(Vehicle, Source);
	Take_StopBody(Vehicle);
}

void FPDRamVehicleHold::Take_StopOrdersAndWeapons(ATankMaster& Vehicle, UObject& Source)
{
	// Not stopped but held: the running order starts again afterwards.
	ICommands* const Commands = &Vehicle;
	if (UCommandData* const Data = Commands->GetIsValidCommandData(); IsValid(Data))
	{
		Data->BeginCommandExecutionHold(&Source);
	}
	constexpr float NoMovement = 0.f;
	Vehicle.SetMobilityRestriction(&Source, NoMovement, NoMovement, NoMovement);
	Vehicle.AcquireMountedWeaponLock(&Source);
	if (URTSNavCollision* const Nav = Vehicle.FindComponentByClass<URTSNavCollision>())
	{
		Nav->EnableAffectNavmesh(false);
	}
}

void FPDRamVehicleHold::Take_StopBody(ATankMaster& Vehicle)
{
	PDAbilityChargeHoldStatics::SetAnchored(Vehicle, true);
	USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh();
	bM_WasSimulating = IsValid(Mesh) && Mesh->IsSimulatingPhysics();
	if (IsValid(Mesh))
	{
		PDAbilityChargeHoldStatics::StopBodyMoving(*Mesh);
		Mesh->SetSimulatePhysics(false);
	}
	M_SolidParts.Reset();
	for (UPrimitiveComponent* const Part : TInlineComponentArray<UPrimitiveComponent*>(&Vehicle))
	{
		const ECollisionEnabled::Type Collision = Part->GetCollisionEnabled();
		if (not CollisionEnabledHasPhysics(Collision))
		{
			continue;
		}
		M_SolidParts.Add({Part, Collision});
		Part->SetCollisionEnabled(CollisionEnabledHasQuery(Collision)
			                          ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void FPDRamVehicleHold::Release_Body(ATankMaster& Vehicle)
{
	// Collision first: the simulation starts with what is solid at that moment.
	for (const FSolidPart& Solid : M_SolidParts)
	{
		if (Solid.Part.IsValid())
		{
			Solid.Part->SetCollisionEnabled(Solid.Collision);
		}
	}
	M_SolidParts.Reset();
	USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh();
	if (bM_WasSimulating && IsValid(Mesh))
	{
		Mesh->SetSimulatePhysics(true);
		PDAbilityChargeHoldStatics::StopBodyMoving(*Mesh);
		Mesh->WakeAllRigidBodies();
	}
	PDAbilityChargeHoldStatics::SetAnchored(Vehicle, false);
}

void FPDRamVehicleHold::Release(const EPDRamRelease How)
{
	ATankMaster* const Vehicle = M_Vehicle.Get();
	UObject* const Source = M_Source.Get();
	M_Vehicle.Reset();
	if (Vehicle == nullptr)
	{
		return;
	}
	if (How != EPDRamRelease::Swallowed)
	{
		Release_Body(*Vehicle);
	}
	// A dead vehicle's weapons stay off and its orders do not start again.
	if (How == EPDRamRelease::Dead || Source == nullptr)
	{
		return;
	}
	Vehicle->ClearMobilityRestriction(Source);
	constexpr bool bUseLastTarget = true;
	Vehicle->ReleaseMountedWeaponLock(Source, bUseLastTarget);
	if (How == EPDRamRelease::Alive)
	{
		// Before the orders: a move that starts again takes the cut out itself.
		if (URTSNavCollision* const Nav = Vehicle->FindComponentByClass<URTSNavCollision>())
		{
			Nav->EnableAffectNavmesh(true);
		}
	}
	ICommands* const Commands = Vehicle;
	if (UCommandData* const Data = Commands->GetIsValidCommandData(); IsValid(Data))
	{
		Data->EndCommandExecutionHold(Source);
	}
}
