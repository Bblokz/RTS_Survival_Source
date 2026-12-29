// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsGrabVehicle.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "PDLegsGrabShapes.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace PDLegsGrabVehiclePrivate
{
	const FName HullName(TEXT("Hull"));
	// Shorter is no gun that a leg could meet.
	constexpr double ShortestGun = 100.0;
}

TArray<const UStaticMeshComponent*> FPDGrabVehicle::GetSolidParts(const AActor& Actor)
{
	TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);
	TArray<const UStaticMeshComponent*> Solid;
	for (const UStaticMeshComponent* const Mesh : Meshes)
	{
		if (not IsValid(Mesh) || not IsValid(Mesh->GetStaticMesh()) || not Mesh->IsQueryCollisionEnabled())
		{
			continue;
		}
		const ECollisionChannel Kind = Mesh->GetCollisionObjectType();
		if (Kind == COLLISION_OBJ_PLAYER || Kind == COLLISION_OBJ_ENEMY || Kind == COLLISION_OBJ_ENEMY_HULL)
		{
			Solid.Add(Mesh);
		}
	}
	Solid.Sort([](const UStaticMeshComponent& First, const UStaticMeshComponent& Second)
	{
		return First.Bounds.SphereRadius > Second.Bounds.SphereRadius;
	});
	return Solid;
}

bool FPDGrabVehicle::AddPart(const UStaticMeshComponent& Part, const bool bIsTurret)
{
	const TSharedPtr<const FPDGrabField> Field = UPDGrabShapes::GetShape(Part);
	if (not Field || not Field->GetIsValid())
	{
		return false;
	}
	M_Parts.Add(&Part);
	M_Target.Parts.Add({Field, FTransform::Identity, bIsTurret});
	return true;
}

TArray<const ACPPTurretsMaster*> FPDGrabVehicle::GetTurrets(const AActor& Vehicle)
{
	TArray<AActor*> Carried;
	Vehicle.GetAllChildActors(Carried);
	TArray<const ACPPTurretsMaster*> Turrets;
	for (const AActor* const Actor : Carried)
	{
		if (const ACPPTurretsMaster* const Turret = Cast<ACPPTurretsMaster>(Actor))
		{
			Turrets.Add(Turret);
		}
	}
	return Turrets;
}

TArray<const UStaticMeshComponent*> FPDGrabVehicle::FindParts(const AActor& Vehicle)
{
	const TArray<const UStaticMeshComponent*> HullParts = GetSolidParts(Vehicle);
	if (HullParts.IsEmpty())
	{
		return {};
	}
	const int32 Named = HullParts.IndexOfByPredicate([](const UStaticMeshComponent* Part)
	{
		return Part->GetFName() == PDLegsGrabVehiclePrivate::HullName;
	});
	TArray<const UStaticMeshComponent*> Parts = {HullParts[FMath::Max(Named, 0)]};
	for (const ACPPTurretsMaster* const Turret : GetTurrets(Vehicle))
	{
		const TArray<const UStaticMeshComponent*> TurretParts = GetSolidParts(*Turret);
		if (not TurretParts.IsEmpty())
		{
			Parts.Append(TurretParts);
			break;
		}
	}
	return Parts;
}

bool FPDGrabVehicle::Read(const AActor& Vehicle)
{
	*this = FPDGrabVehicle();
	M_Vehicle = &Vehicle;
	const TArray<const UStaticMeshComponent*> Parts = FindParts(Vehicle);
	if (Parts.IsEmpty() || not AddPart(*Parts[0], false))
	{
		return false;
	}
	for (int32 Part = 1; Part < Parts.Num(); ++Part)
	{
		if (AddPart(*Parts[Part], true) && not M_Turret.IsValid())
		{
			const USceneComponent* const Mesh = Parts[Part]->GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
			M_Turret = IsValid(Mesh) ? Mesh : Parts[Part];
		}
	}
	for (const ACPPTurretsMaster* const Turret : GetTurrets(Vehicle))
	{
		ReadGun(*Turret);
	}
	return Update();
}

void FPDGrabVehicle::ReadGun(const ACPPTurretsMaster& Turret)
{
	const USkeletalMeshComponent* const Mesh = Turret.FindComponentByClass<USkeletalMeshComponent>();
	if (not IsValid(Mesh))
	{
		return;
	}
	const auto GetLength = [](const USkeletalMeshComponent& Gun, const FName Socket)
	{
		return FVector::Dist2D(Gun.GetSocketLocation(Socket), Gun.GetComponentLocation());
	};
	double Longest = M_Gun.IsValid() ? GetLength(*M_Gun, M_Muzzle) : PDLegsGrabVehiclePrivate::ShortestGun;
	for (const FName Socket : Mesh->GetAllSocketNames())
	{
		if (GetLength(*Mesh, Socket) > Longest)
		{
			Longest = GetLength(*Mesh, Socket);
			M_Gun = Mesh;
			M_Muzzle = Socket;
		}
	}
}

bool FPDGrabVehicle::Update()
{
	if (not M_Vehicle.IsValid() || M_Parts.IsEmpty() || not M_Parts[0].IsValid())
	{
		return false;
	}
	const FTransform& Hull = M_Parts[0]->GetComponentTransform();
	M_Place = FTransform(Hull.GetRotation(), Hull.GetLocation());
	for (int32 Part = 0; Part < M_Parts.Num(); ++Part)
	{
		if (M_Parts[Part].IsValid())
		{
			const FTransform Place = M_Parts[Part]->GetComponentTransform().GetRelativeTransform(M_Place);
			// A turret only turns about the axis up; how a gun tips does not matter for its roof.
			M_Target.Parts[Part].Place = FTransform(FRotator(0.0, Place.Rotator().Yaw, 0.0).Quaternion(),
				Place.GetLocation(), Place.GetScale3D());
		}
	}
	M_Target.GroundHeight = M_Place.InverseTransformPosition(M_Vehicle->GetActorLocation()).Z;
	M_Target.bHasTurret = M_Turret.IsValid();
	if (M_Turret.IsValid())
	{
		const FTransform Turret = M_Turret->GetComponentTransform().GetRelativeTransform(M_Place);
		M_Target.Axis = Turret.GetLocation();
		M_Target.TurretYaw = FMath::DegreesToRadians(Turret.Rotator().Yaw);
	}
	M_Target.bHasGun = M_Gun.IsValid();
	if (M_Gun.IsValid())
	{
		M_Target.GunTo = M_Place.InverseTransformPosition(M_Gun->GetSocketLocation(M_Muzzle));
		const FVector Base = M_Place.InverseTransformPosition(M_Gun->GetComponentLocation());
		M_Target.GunFrom = FVector(Base.X, Base.Y, M_Target.GunTo.Z);
	}
	return true;
}
