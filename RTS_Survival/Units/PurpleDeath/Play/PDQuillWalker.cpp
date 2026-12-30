// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDQuillWalker.h"

#include "PDQuillTurret.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

APDQuillWalker::APDQuillWalker(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Wider than a light tank, but it steps between houses instead of breaking them.
	NavAgentType = ERTSNavAgents::MediumTank;
}

FPDHull APDQuillWalker::GetHull() const
{
	using namespace PDUnitNumbers::QuillWalker;
	return {ETankSubtype::Tank_PD_QuillWalker, ArmorFront, ArmorSide, ArmorRear};
}

float APDQuillWalker::GetBraceSeconds() const
{
	return PDUnitNumbers::QuillWalker::BraceSeconds;
}

APDQuillTurret* APDQuillWalker::GetQuillTurret() const
{
	return Cast<APDQuillTurret>(GetCarriedTurret());
}

void APDQuillWalker::OnTurretReady(ACPPTurretsMaster& Turret)
{
	APDQuillTurret* const Quill = Cast<APDQuillTurret>(&Turret);
	if (not IsValid(Quill))
	{
		RTSFunctionLibrary::ReportError("The turret of the Quill Walker is no quill: " + GetName());
		return;
	}
	Quill->OnQuillShot.BindUObject(this, &APDQuillWalker::OnQuillShot);
}

void APDQuillWalker::OnWaitsForBrace(ACPPTurretsMaster& Turret)
{
	if (APDQuillTurret* const Quill = Cast<APDQuillTurret>(&Turret))
	{
		Quill->GrowNextQuill();
	}
}

void APDQuillWalker::OnQuillShot()
{
	const APDQuillTurret* const Turret = GetQuillTurret();
	UPDVehicleLegsAnimInstance* const Legs = GetLegs();
	if (not IsValid(Turret) || not IsValid(Legs))
	{
		return;
	}
	constexpr float NormalShot = 1.f;
	Legs->PlayRecoil(NormalShot, -Turret->GetQuillDirection());
}
