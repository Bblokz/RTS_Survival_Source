// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "TE_FastUnloadKit.h"

#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace FastUnloadKitSettings
{
	constexpr float UnloadSpeedMultiplier = 1.33f;
}

UTE_FastUnloadKit::UTE_FastUnloadKit()
	: M_UnloadSpeedMultiplier(FastUnloadKitSettings::UnloadSpeedMultiplier)
{
	Technology = ETechnology::Tech_FieldKit_FastUnload;
	// The three German buildings with an unload rig.
	NomadicsToApplyTo = {
		ENomadicSubtype::Nomadic_GerHq,
		ENomadicSubtype::Nomadic_GerRefinery,
		ENomadicSubtype::Nomadic_GerMetalVault,
	};
}

void UTE_FastUnloadKit::ApplyOnNomadic_Internal(ANomadicVehicle* Nomadic)
{
	if (not IsValid(Nomadic))
	{
		return;
	}
	UResourceDropOff* DropOff = Nomadic->GetResourceDropOff();
	if (not IsValid(DropOff))
	{
		RTSFunctionLibrary::ReportError("Fast Unload field kit: no resource drop-off on " + Nomadic->GetName());
		return;
	}
	DropOff->SetUnloadSpeedMultiplier(M_UnloadSpeedMultiplier);
}
