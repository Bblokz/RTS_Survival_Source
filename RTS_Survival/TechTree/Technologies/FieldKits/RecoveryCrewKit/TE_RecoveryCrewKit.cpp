// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "TE_RecoveryCrewKit.h"

#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UTE_RecoveryCrewKit::UTE_RecoveryCrewKit()
{
	Technology = ETechnology::Tech_FieldKit_RecoveryCrews;
	// The two German vehicle factories (owner's pick, 2026-12-03).
	NomadicsToApplyTo = {
		ENomadicSubtype::Nomadic_GerLightSteelForge,
		ENomadicSubtype::Nomadic_GerMedTankFactory,
	};
}

void UTE_RecoveryCrewKit::ApplyOnNomadic_Internal(ANomadicVehicle* Nomadic)
{
	if (not IsValid(Nomadic))
	{
		return;
	}
	URecoveryCrewComponent* CrewComponent = Nomadic->FindComponentByClass<URecoveryCrewComponent>();
	if (not IsValid(CrewComponent))
	{
		CrewComponent = NewObject<URecoveryCrewComponent>(Nomadic, TEXT("RecoveryCrewKit"));
		if (not IsValid(CrewComponent))
		{
			RTSFunctionLibrary::ReportError("Recovery Crews field kit: could not add the crew component to "
				+ Nomadic->GetName());
			return;
		}
		Nomadic->AddInstanceComponent(CrewComponent);
		CrewComponent->RegisterComponent();
	}
	// A second apply only refreshes the settings; it never adds a second crew.
	CrewComponent->ApplyKit(M_CrewSettings);
}
