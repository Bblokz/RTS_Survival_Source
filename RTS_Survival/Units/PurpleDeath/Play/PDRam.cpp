// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDRam.h"

#include "PDUnitNumbers.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"

APDRam::APDRam(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The paths of a medium tank; that it also breaks heavy walls and houses comes from its USpikedHullComponent.
	NavAgentType = ERTSNavAgents::MediumTank;
}

FPDHull APDRam::GetHull() const
{
	using namespace PDUnitNumbers::Ram;
	return {ETankSubtype::Tank_PD_Ram, ArmorFront, ArmorSide, ArmorRear};
}

FPDContact APDRam::GetContact() const
{
	using namespace PDUnitNumbers::Ram;
	static const FName DrillName(TEXT("PD_RamDrill"));
	return {DrillName, DrillReachCm, DrillYawDegrees, DrillSecondsBetween, HuntRangeCm};
}
