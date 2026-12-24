// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Turret/Clearance/TurretClearanceComponent.h"

#include "Components/ChildActorComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "TimerManager.h"

namespace TurretClearancePrivate
{
	// Outside every range a gun can reach, so it leaves the turret's own pitch alone.
	constexpr float FreePitch = 90.f;
	constexpr float StraightBackYaw = 180.f;
}

UTurretClearanceComponent::UTurretClearanceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTurretClearanceComponent::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	if (RearTurretComponentName.IsNone() || not IsValid(World))
	{
		return;
	}
	// The vehicle's blueprint sets up its main turret in its own BeginPlay, which runs after this one.
	TWeakObjectPtr<UTurretClearanceComponent> WeakThis(this);
	World->GetTimerManager().SetTimerForNextTick([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->SetupTurretsByName();
		}
	});
}

void UTurretClearanceComponent::SetupTurretsByName()
{
	ATankMaster* Tank = Cast<ATankMaster>(GetOwner());
	ACPPTurretsMaster* MainTurret = FindTurret(MainTurretComponentName);
	ACPPTurretsMaster* RearTurret = FindTurret(RearTurretComponentName);
	if (not IsValid(Tank) || not IsValid(MainTurret) || not IsValid(RearTurret))
	{
		RTSFunctionLibrary::ReportError("Two-turret vehicle without a tank or one of its turrets: "
			+ GetNameSafe(GetOwner()) + "\n See UTurretClearanceComponent::SetupTurretsByName");
		return;
	}
	if (not Tank->Turrets.Contains(RearTurret))
	{
		Tank->SetupTurret(RearTurret);
	}
	SetupRearTurretArmor(*Tank, *RearTurret);
	InitTurretClearance(MainTurret, RearTurret);
	Tank->SetTurretsToAutoEngage(false);
}

ACPPTurretsMaster* UTurretClearanceComponent::FindTurret(const FName ComponentName) const
{
	TInlineComponentArray<UChildActorComponent*> Mounts(GetOwner());
	for (const UChildActorComponent* Mount : Mounts)
	{
		if (IsValid(Mount) && Mount->GetFName() == ComponentName)
		{
			return Cast<ACPPTurretsMaster>(Mount->GetChildActor());
		}
	}
	return nullptr;
}

void UTurretClearanceComponent::SetupRearTurretArmor(const ATankMaster& Tank, const ACPPTurretsMaster& RearTurret) const
{
	if (RearTurretArmor.IsEmpty())
	{
		return;
	}
	UArmorCalculation* ArmorCalculation = Tank.FindComponentByClass<UArmorCalculation>();
	const URTSComponent* RTSComponent = Tank.FindComponentByClass<URTSComponent>();
	UMeshComponent* ArmorMesh = nullptr;
	TInlineComponentArray<UMeshComponent*> Meshes(&RearTurret);
	for (UMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->GetFName() == RearArmorMeshName)
		{
			ArmorMesh = Mesh;
			break;
		}
	}
	if (not IsValid(ArmorCalculation) || not IsValid(RTSComponent) || not IsValid(ArmorMesh))
	{
		RTSFunctionLibrary::ReportError("No armour for the rear turret of: " + Tank.GetName()
			+ "\n See UTurretClearanceComponent::SetupRearTurretArmor");
		return;
	}
	ArmorCalculation->InitArmorCalculation(ArmorMesh, RearTurretArmor, RTSComponent->GetOwningPlayer());
}

void UTurretClearanceComponent::InitTurretClearance(ACPPTurretsMaster* MainTurret, ACPPTurretsMaster* RearTurret)
{
	if (not IsValid(MainTurret) || not IsValid(RearTurret))
	{
		RTSFunctionLibrary::ReportError("Turret clearance needs both turrets of: " + GetNameSafe(GetOwner())
			+ "\n See UTurretClearanceComponent::InitTurretClearance");
		return;
	}
	M_MainTurret = MainTurret;
	M_RearTurret = RearTurret;
	M_RearMaxPitch = TurretClearancePrivate::FreePitch;
	SetComponentTickEnabled(true);
}

void UTurretClearanceComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                              FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not M_MainTurret.IsValid() || not M_RearTurret.IsValid())
	{
		// A turret went with the dying vehicle.
		SetComponentTickEnabled(false);
		return;
	}
	const float MainYawFromBack = TurretClearancePrivate::StraightBackYaw - FMath::Abs(GetYawOnVehicle(*M_MainTurret));
	UpdateMainGunLift(MainYawFromBack);
	UpdateRearTurret(MainYawFromBack, DeltaTime);
}

void UTurretClearanceComponent::UpdateMainGunLift(const float MainYawFromBack) const
{
	const float MinPitch = GetBlendedPitch(MainYawFromBack, ClearanceSettings.FullLiftYawFromBack,
	                                       ClearanceSettings.NoLiftYawFromBack, ClearanceSettings.MainGunLiftPitch,
	                                       M_MainTurret->GetMinTurretPitch());
	M_MainTurret->SetAnimationPitchLimits(MinPitch, TurretClearancePrivate::FreePitch);
}

void UTurretClearanceComponent::UpdateRearTurret(const float MainYawFromBack, const float DeltaTime)
{
	const bool bGiveWay = MainYawFromBack <= ClearanceSettings.GiveWayMainYawFromBack;
	const float WantedMaxPitch = bGiveWay
		                             ? ClearanceSettings.RearGunMaxPitchUnderBarrel
		                             : TurretClearancePrivate::FreePitch;
	M_RearMaxPitch = FMath::FInterpConstantTo(M_RearMaxPitch, WantedMaxPitch, DeltaTime,
	                                          ClearanceSettings.RearPitchLimitSpeed);

	const float RearYawFromFront = FMath::Abs(GetYawOnVehicle(*M_RearTurret));
	const float MinPitch = GetBlendedPitch(RearYawFromFront, ClearanceSettings.FullRoofPitchYawFromFront,
	                                       ClearanceSettings.NoRoofPitchYawFromFront, ClearanceSettings.RearGunRoofPitch,
	                                       M_RearTurret->GetMinTurretPitch());
	// The roof wins: a turret still leaving the front arc keeps its guns above the main turret.
	M_RearTurret->SetAnimationPitchLimits(MinPitch, FMath::Max(M_RearMaxPitch, MinPitch));
	M_RearTurret->SetClosedYawArc(GetOwner()->GetActorForwardVector(),
	                              bGiveWay ? ClearanceSettings.RearClosedFrontHalfArc : 0.f);
}

float UTurretClearanceComponent::GetYawOnVehicle(const ACPPTurretsMaster& Turret) const
{
	const FVector GunDirection = GetOwner()->GetActorTransform().InverseTransformVectorNoScale(
		Turret.GetActorForwardVector());
	return GunDirection.Rotation().Yaw;
}

float UTurretClearanceComponent::GetBlendedPitch(const float YawAway, const float InsideYaw, const float OutsideYaw,
                                                 const float PitchInside, const float PitchOutside)
{
	return FMath::GetMappedRangeValueClamped(FVector2f(InsideYaw, OutsideYaw), FVector2f(PitchInside, PitchOutside),
	                                         YawAway);
}
