// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_SinkholeGrip.h"

#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "PDAbility_SinkholeNumbers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace PDAbilitySinkholeGripStatics
{
	// For a hull whose collision is not there yet.
	const FBox UnknownHull(FVector(-300.f, -170.f, 0.f), FVector(300.f, 170.f, 180.f));
	// Where tanks have their aim points when they give none.
	constexpr float UsualAimHeightCm = 100.f;

	FBox MeasureHull(const USkeletalMeshComponent* Mesh, const FVector& Scale)
	{
		if (not IsValid(Mesh))
		{
			return UnknownHull;
		}
		const FTransform ScaleOnly(FQuat::Identity, FVector::ZeroVector, Scale);
		const FBox Box = RTSVehicleFootprint::GetChassisCollisionBox(Mesh, ScaleOnly);
		return Box.IsValid ? Box : UnknownHull;
	}

	/** @return World height of the highest visible mesh of the turrets, or Lowest when there is none. */
	double FindTurretTop(const ATankMaster& Vehicle, const double Lowest)
	{
		double Top = Lowest;
		for (const ACPPTurretsMaster* const Turret : Vehicle.GetTurrets())
		{
			if (not IsValid(Turret))
			{
				continue;
			}
			for (const UMeshComponent* const Mesh : TInlineComponentArray<UMeshComponent*>(Turret))
			{
				if (Mesh->IsVisible())
				{
					Top = FMath::Max(Top, Mesh->Bounds.GetBox().Max.Z);
				}
			}
		}
		return Top;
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

UPDAbility_SinkholeGrip::UPDAbility_SinkholeGrip()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// After the timers: the vehicle's own checks for a hull on its side must not have the last word in a frame.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

UPDAbility_SinkholeGrip* UPDAbility_SinkholeGrip::FindOn(const AActor& Actor)
{
	return Actor.FindComponentByClass<UPDAbility_SinkholeGrip>();
}

UPDAbility_SinkholeGrip* UPDAbility_SinkholeGrip::StartOn(ATrackedTankMaster& Vehicle, const FVector& WormLocation)
{
	if (FindOn(Vehicle) != nullptr)
	{
		return nullptr;
	}
	UPDAbility_SinkholeGrip* const Grip = NewObject<UPDAbility_SinkholeGrip>(&Vehicle);
	Grip->RegisterComponent();
	Grip->Begin(Vehicle, WormLocation);
	return Grip;
}

FVector UPDAbility_SinkholeGrip::GetMouthPlace() const
{
	const AActor* const Vehicle = GetOwner();
	return IsValid(Vehicle) ? Vehicle->GetActorTransform().TransformPosition(M_MouthLocal) : M_BellyPivot;
}

void UPDAbility_SinkholeGrip::Begin(ATrackedTankMaster& Vehicle, const FVector& WormLocation)
{
	M_Clock = FPDSinkholeClock();
	Begin_Measure(Vehicle, WormLocation);
	Begin_Take(Vehicle);
	bM_IsHolding = true;
	// Told before the wreck is made.
	if (FOnUnitDies* const Dies = Vehicle.GetOnUnitDiesDelegate())
	{
		M_DeathHandle = Dies->AddUObject(this, &UPDAbility_SinkholeGrip::OnVehicleDies);
	}
	SetComponentTickEnabled(true);
}

void UPDAbility_SinkholeGrip::Begin_Measure(ATrackedTankMaster& Vehicle, const FVector& WormLocation)
{
	using namespace PDAbilitySinkholeGripStatics;
	M_Start = Vehicle.GetActorTransform();
	const USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh();
	const FBox Hull = MeasureHull(Mesh, M_Start.GetScale3D());
	const FVector Middle = Hull.GetCenter();
	M_BellyPivot = M_Start.GetLocation() + M_Start.GetRotation().RotateVector(FVector(Middle.X, Middle.Y, Hull.Min.Z));
	M_TowardsWorm = (WormLocation - M_BellyPivot).GetSafeNormal2D();

	const float HullHeight = static_cast<float>(Hull.Max.Z - Hull.Min.Z);
	M_WholeHeightCm = FMath::Max(HullHeight,
	                             static_cast<float>(FindTurretTop(Vehicle, M_BellyPivot.Z) - M_BellyPivot.Z));
	M_DepthCm = PDSinkholeRules::GetSinkDepthCm(HullHeight, M_WholeHeightCm);

	TArray<FVector> AimOffsets;
	Vehicle.GetAimOffsetPoints(AimOffsets);
	M_AimAboveBellyCm = AimOffsets.IsEmpty() ? UsualAimHeightCm : TNumericLimits<float>::Max();
	for (const FVector& Offset : AimOffsets)
	{
		M_AimAboveBellyCm = FMath::Min(M_AimAboveBellyCm,
		                               static_cast<float>(M_Start.TransformPosition(Offset).Z - M_BellyPivot.Z));
	}

	// On the side of the hull that faces the worm, in unscaled mesh space so that it can be transformed back.
	const FBox Local = MeasureHull(Mesh, FVector::OneVector);
	M_MouthLocal = M_Start.InverseTransformPosition(WormLocation);
	M_MouthLocal.X = FMath::Clamp(M_MouthLocal.X, Local.Min.X, Local.Max.X);
	M_MouthLocal.Y = FMath::Clamp(M_MouthLocal.Y, Local.Min.Y, Local.Max.Y);
	M_MouthLocal.Z = FMath::Lerp(Local.Min.Z, Local.Max.Z, PDAbilitySinkholeNumbers::MouthHeightShare);
}

void UPDAbility_SinkholeGrip::Begin_Take(ATrackedTankMaster& Vehicle)
{
	// Not stopped but held: the running order starts again afterwards.
	ICommands* const Commands = &Vehicle;
	if (UCommandData* const Data = Commands->GetIsValidCommandData(); IsValid(Data))
	{
		Data->BeginCommandExecutionHold(this);
	}
	constexpr float NoMovement = 0.f;
	Vehicle.SetMobilityRestriction(this, NoMovement, NoMovement, NoMovement);
	// Off while the hull moves, so that the mesh is not rebuilt every frame.
	SetBlocksPaths(Vehicle, false);

	if (UTrackPhysicsMovement* const Movement = Vehicle.GetTrackPhysicsMovement())
	{
		Movement->SetIsAnchored(true);
	}
	USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh();
	bM_WasSimulating = IsValid(Mesh) && Mesh->IsSimulatingPhysics();
	if (IsValid(Mesh))
	{
		PDAbilitySinkholeGripStatics::StopBodyMoving(*Mesh);
		Mesh->SetSimulatePhysics(false);
	}
}

void UPDAbility_SinkholeGrip::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                            FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ATrackedTankMaster* const Vehicle = Cast<ATrackedTankMaster>(GetOwner());
	if (not bM_IsHolding || not IsValid(Vehicle))
	{
		return;
	}
	if (Vehicle->GetIsSwallowed())
	{
		Finish(EGiveBack::Swallowed);
		return;
	}
	if (Vehicle->GetAttachParentActor() != nullptr)
	{
		Finish(EGiveBack::Carried);
		return;
	}
	if (not Vehicle->IsUnitAlive())
	{
		Finish(EGiveBack::Dead);
		return;
	}
	M_Clock.Advance(DeltaTime);
	if (M_Clock.GetIsOver())
	{
		Finish(EGiveBack::Alive);
		return;
	}
	Place(*Vehicle);
	SetBlocksPaths(*Vehicle, not M_Clock.bIsRising && M_Clock.Alpha >= 1.f);
}

void UPDAbility_SinkholeGrip::Place(ATrackedTankMaster& Vehicle) const
{
	const float Amount = FMath::SmoothStep(0.f, 1.f, M_Clock.Alpha);
	Vehicle.SetActorTransform(
		PDSinkholeRules::GetSunkTransform(M_Start, M_BellyPivot, M_TowardsWorm, M_DepthCm, Amount), false, nullptr,
		ETeleportType::TeleportPhysics);
	if (USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh())
	{
		Mesh->ComponentVelocity = FVector::ZeroVector;
	}
	const float Lift = PDSinkholeRules::GetAimLiftCm(M_AimAboveBellyCm, M_DepthCm * Amount, M_WholeHeightCm);
	const float Scale = static_cast<float>(M_Start.GetScale3D().Z);
	Vehicle.SetAimPointLift(Scale > UE_KINDA_SMALL_NUMBER ? Lift / Scale : 0.f);
}

void UPDAbility_SinkholeGrip::SetBlocksPaths(ATrackedTankMaster& Vehicle, const bool bBlocks)
{
	// Does nothing when it is already so.
	if (URTSNavCollision* const Nav = Vehicle.FindComponentByClass<URTSNavCollision>())
	{
		Nav->EnableAffectNavmesh(bBlocks);
	}
}

void UPDAbility_SinkholeGrip::OnVehicleDies()
{
	const ATankMaster* const Vehicle = Cast<ATankMaster>(GetOwner());
	Finish(IsValid(Vehicle) && Vehicle->GetIsSwallowed() ? EGiveBack::Swallowed : EGiveBack::Dead);
}

void UPDAbility_SinkholeGrip::Finish(const EGiveBack How)
{
	if (not bM_IsHolding)
	{
		return;
	}
	bM_IsHolding = false;
	SetComponentTickEnabled(false);
	ATrackedTankMaster* const Vehicle = Cast<ATrackedTankMaster>(GetOwner());
	if (IsValid(Vehicle))
	{
		if (FOnUnitDies* const Dies = Vehicle->GetOnUnitDiesDelegate())
		{
			Dies->Remove(M_DeathHandle);
		}
		Vehicle->SetAimPointLift(0.f);
		Finish_Body(*Vehicle, How);
		Finish_Orders(*Vehicle, How);
	}
	DestroyComponent();
}

void UPDAbility_SinkholeGrip::Finish_Body(ATrackedTankMaster& Vehicle, const EGiveBack How) const
{
	if (How == EGiveBack::Swallowed)
	{
		return;
	}
	USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh();
	// A carrier places it and gives it its physics back when it sets it down.
	if (How != EGiveBack::Carried && IsValid(Mesh))
	{
		Vehicle.SetActorTransform(M_Start, false, nullptr, ETeleportType::TeleportPhysics);
		if (bM_WasSimulating)
		{
			Mesh->SetSimulatePhysics(true);
			PDAbilitySinkholeGripStatics::StopBodyMoving(*Mesh);
			Mesh->WakeAllRigidBodies();
		}
	}
	// An ability may have taken hold of the hull while it was down; that one stays.
	if (Vehicle.GetIsHullHeldByAbility())
	{
		Vehicle.SetHullHeldByAbility(true);
		return;
	}
	if (UTrackPhysicsMovement* const Movement = Vehicle.GetTrackPhysicsMovement())
	{
		Movement->SetIsAnchored(false);
	}
}

void UPDAbility_SinkholeGrip::Finish_Orders(ATrackedTankMaster& Vehicle, const EGiveBack How)
{
	// The orders of a dead vehicle do not start again.
	if (How == EGiveBack::Dead)
	{
		return;
	}
	Vehicle.ClearMobilityRestriction(this);
	if (How == EGiveBack::Alive)
	{
		// Before the orders: a move that starts again takes the cut out itself.
		SetBlocksPaths(Vehicle, true);
	}
	ICommands* const Commands = &Vehicle;
	if (UCommandData* const Data = Commands->GetIsValidCommandData(); IsValid(Data))
	{
		Data->EndCommandExecutionHold(this);
	}
}

void UPDAbility_SinkholeGrip::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Still holding here means the vehicle itself is going away.
	bM_IsHolding = false;
	Super::EndPlay(EndPlayReason);
}
