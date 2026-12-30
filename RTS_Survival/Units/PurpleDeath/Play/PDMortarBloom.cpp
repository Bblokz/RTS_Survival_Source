// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDMortarBloom.h"

#include "PDPodTube.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDMortarBloomStatics
{
	// It carries more on its back than the Quill Walker and sways under it.
	constexpr float CarriedWeight = 0.8f;
}

APDMortarBloom::APDMortarBloom(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NavAgentType = ERTSNavAgents::MediumTank;
}

FPDHull APDMortarBloom::GetHull() const
{
	using namespace PDUnitNumbers::MortarBloom;
	return {ETankSubtype::Tank_PD_MortarBloom, ArmorFront, ArmorSide, ArmorRear};
}

float APDMortarBloom::GetBraceSeconds() const
{
	return PDUnitNumbers::MortarBloom::BraceSeconds;
}

APDPodTube* APDMortarBloom::GetPodTube() const
{
	return Cast<APDPodTube>(GetCarriedTurret());
}

void APDMortarBloom::SetupWeapons(const int32 OwningPlayer)
{
	Super::SetupWeapons(OwningPlayer);
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs())
	{
		Legs->SetCarriedWeight(PDMortarBloomStatics::CarriedWeight);
	}
}

void APDMortarBloom::OnTurretReady(ACPPTurretsMaster& Turret)
{
	APDPodTube* const Tube = Cast<APDPodTube>(&Turret);
	if (not IsValid(Tube))
	{
		RTSFunctionLibrary::ReportError("The turret of the Mortar Bloom is no pod tube: " + GetName());
		return;
	}
	Tube->OnThrow.BindUObject(this, &APDMortarBloom::OnThrow);
}

void APDMortarBloom::OnThrow(const FVector& Direction)
{
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs())
	{
		Legs->PlayThrow(Direction, PDUnitNumbers::MortarBloom::ThrowSeconds);
	}
}
