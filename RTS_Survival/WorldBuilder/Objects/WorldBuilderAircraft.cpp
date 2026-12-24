// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderAircraft.h"

#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WorldBuilderAircraftPrivate
{
	// The settings are protected in the aircraft class; other tools of the game read them by name as well.
	const FName SettingsName(TEXT("M_AircraftMovementSettings"));

	FAircraftMovementData* FindSettings(AAircraftMaster& Aircraft)
	{
		const FStructProperty* const Property = FindFProperty<FStructProperty>(AAircraftMaster::StaticClass(), SettingsName);
		const bool bIsKnown = Property && Property->Struct == FAircraftMovementData::StaticStruct();
		return bIsKnown ? Property->ContainerPtrToValuePtr<FAircraftMovementData>(&Aircraft) : nullptr;
	}
}

double WorldBuilderAircraft::GetHeightCm(const UClass& AircraftClass, const bool bIsAirborne)
{
	AAircraftMaster* const Defaults = Cast<AAircraftMaster>(AircraftClass.GetDefaultObject());
	if (not IsValid(Defaults))
	{
		return 0.0;
	}
	if (bIsAirborne)
	{
		return Defaults->GetTakeOffHeight();
	}
	const FAircraftMovementData* const Settings = WorldBuilderAircraftPrivate::FindSettings(*Defaults);
	return Settings ? Settings->DropLandingHeight : 0.0;
}

void WorldBuilderAircraft::SetIsAirborne(AActor& Aircraft, const bool bIsAirborne)
{
	AAircraftMaster* const Master = Cast<AAircraftMaster>(&Aircraft);
	FAircraftMovementData* const Settings = IsValid(Master) ? WorldBuilderAircraftPrivate::FindSettings(*Master) : nullptr;
	if (not Settings)
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom map: cannot choose how this aircraft starts: ") + Aircraft.GetName());
		return;
	}
	Settings->bM_StartedAsLanded = not bIsAirborne;
}
