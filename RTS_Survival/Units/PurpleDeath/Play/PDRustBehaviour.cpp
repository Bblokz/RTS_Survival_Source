// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDRustBehaviour.h"

#include "PDUnitNumbers.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

UPDRustBehaviour::UPDRustBehaviour()
{
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	BehaviourIcon = EBehaviourIcon::DamagedTurret;
	M_BuffType = EBuffDebuffType::Debuff;
	M_LifeTimeDuration = PDUnitNumbers::RustSwarm::RustSeconds;
	RotationSpeedMultiplier = PDUnitNumbers::RustSwarm::TurretTurnShare;
	M_TitleText = TEXT("Rust");
	M_DisplayText = TEXT("Thinner armor and a jammed turret until the swarm is gone");
}

void UPDRustBehaviour::ApplyTo(AActor& Unit)
{
	UBehaviourComp* const Behaviours = Unit.IsA<ATankMaster>() ? Unit.FindComponentByClass<UBehaviourComp>() : nullptr;
	if (not IsValid(Behaviours))
	{
		return;
	}
	if (UBehaviour* const Rust = Behaviours->GetBehaviourByClass(StaticClass()))
	{
		Rust->RefreshLifetime();
		// Molten metal that has cooled meanwhile sets the armour back.
		ThinArmor(&Unit, PDUnitNumbers::RustSwarm::ArmorShare);
		return;
	}
	Behaviours->AddBehaviour(StaticClass());
}

void UPDRustBehaviour::OnAdded(AActor* const BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	ThinArmor(BehaviourOwner, PDUnitNumbers::RustSwarm::ArmorShare);
}

void UPDRustBehaviour::OnRemoved(AActor* const BehaviourOwner)
{
	constexpr float AllOfIt = 1.f;
	ThinArmor(BehaviourOwner, AllOfIt);
	Super::OnRemoved(BehaviourOwner);
}

void UPDRustBehaviour::ThinArmor(const AActor* const Vehicle, const float Share)
{
	// Not every vehicle has armour plates.
	UArmorCalculation* const Armor = IsValid(Vehicle) ? Vehicle->FindComponentByClass<UArmorCalculation>() : nullptr;
	if (IsValid(Armor))
	{
		Armor->SetTimedArmorMultiplier(Share);
	}
}
