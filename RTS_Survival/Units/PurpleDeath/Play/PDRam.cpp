// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDRam.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PDRamDrillComponent.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"

APDRam::APDRam(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Drill = CreateDefaultSubobject<UPDRamDrillComponent>(TEXT("Drill"));
	// The paths of a medium tank; that it also breaks heavy walls and houses comes from its USpikedHullComponent.
	NavAgentType = ERTSNavAgents::MediumTank;
}

FPDHull APDRam::GetHull() const
{
	using namespace PDUnitNumbers::Ram;
	return {ETankSubtype::Tank_PD_Ram, ArmorFront, ArmorSide, ArmorRear};
}

float APDRam::GetVehicleHighestWeaponRange() const
{
	return PDUnitNumbers::Ram::HuntRangeCm;
}

void APDRam::SetupWeapons(const int32 OwningPlayer)
{
	if (not IsValid(ChassisMesh) || not IsValid(Drill))
	{
		return;
	}
	M_DrillPoint = NewObject<UStaticMeshComponent>(this, TEXT("DrillPoint"));
	M_DrillPoint->SetupAttachment(ChassisMesh);
	M_DrillPoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_DrillPoint->SetCanEverAffectNavigation(false);
	M_DrillPoint->RegisterComponent();
	Drill->OnStab.BindUObject(this, &APDRam::OnDrillStab);
	Drill->InitDrill(*ChassisMesh, *M_DrillPoint, OwningPlayer);
	SetupHullWeapon(Drill);
}

void APDRam::OnDrillStab(const FVector& WorldTarget)
{
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs())
	{
		Legs->PlayLunge(WorldTarget, PDUnitNumbers::Ram::DrillSecondsBetween);
	}
}
