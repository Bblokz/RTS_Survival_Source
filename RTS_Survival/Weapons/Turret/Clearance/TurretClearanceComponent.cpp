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
	const bool bHasSecondTurret = not RearTurretComponentName.IsNone() || not DeckTurrets.IsEmpty();
	if (not bHasSecondTurret || not IsValid(World))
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
	if (IsValid(Tank) && IsValid(MainTurret) && not DeckTurrets.IsEmpty())
	{
		SetupDeckTurrets(*Tank, *MainTurret);
		return;
	}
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
	SetupSecondTurretArmor(*Tank, *RearTurret, RearTurretArmor);
	InitTurretClearance(MainTurret, RearTurret);
	Tank->SetTurretsToAutoEngage(false);
}

void UTurretClearanceComponent::SetupDeckTurrets(ATankMaster& Tank, ACPPTurretsMaster& MainTurret)
{
	for (const FDeckTurret& DeckTurret : DeckTurrets)
	{
		ACPPTurretsMaster* Turret = FindTurret(DeckTurret.ComponentName);
		if (not IsValid(Turret))
		{
			RTSFunctionLibrary::ReportError("Tank without its deck turret " + DeckTurret.ComponentName.ToString()
				+ ": " + Tank.GetName() + "\n See UTurretClearanceComponent::SetupDeckTurrets");
			continue;
		}
		if (not Tank.Turrets.Contains(Turret))
		{
			Tank.SetupTurret(Turret);
		}
		SetupSecondTurretArmor(Tank, *Turret, DeckTurret.Armor);
		// The turret keeps the arc relative to its mount, so once is enough.
		Turret->SetClosedYawArc(Tank.GetActorTransform().TransformVectorNoScale(DeckTurret.GetClosedDirection()),
		                        DeckTurret.ClosedArcHalfAngle);
	}
	M_MainTurret = &MainTurret;
	SetComponentTickEnabled(true);
	Tank.SetTurretsToAutoEngage(false);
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

void UTurretClearanceComponent::SetupSecondTurretArmor(const ATankMaster& Tank, const ACPPTurretsMaster& SecondTurret,
                                                       const TArray<FArmorSettings>& Armor) const
{
	if (Armor.IsEmpty())
	{
		return;
	}
	UArmorCalculation* ArmorCalculation = Tank.FindComponentByClass<UArmorCalculation>();
	const URTSComponent* RTSComponent = Tank.FindComponentByClass<URTSComponent>();
	UMeshComponent* ArmorMesh = nullptr;
	TInlineComponentArray<UMeshComponent*> Meshes(&SecondTurret);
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
		RTSFunctionLibrary::ReportError("No armour for the second turret of: " + Tank.GetName()
			+ "\n See UTurretClearanceComponent::SetupSecondTurretArmor");
		return;
	}
	ArmorCalculation->InitArmorCalculation(ArmorMesh, Armor, RTSComponent->GetOwningPlayer());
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
	if (not DeckTurrets.IsEmpty())
	{
		TickMainGunOverDeck();
		return;
	}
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

void UTurretClearanceComponent::TickMainGunOverDeck()
{
	if (not M_MainTurret.IsValid())
	{
		// The turret went with the dying vehicle.
		SetComponentTickEnabled(false);
		return;
	}
	M_MainTurret->SetAnimationPitchLimits(
		DeckClearanceSettings.GetLowestMainGunPitch(GetYawOnVehicle(*M_MainTurret), M_MainTurret->GetMinTurretPitch()),
		TurretClearancePrivate::FreePitch);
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
