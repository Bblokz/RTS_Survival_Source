// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/TeamWeapons/TeamWeaponBarrageLog.h"

#include "Engine/World.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"

DEFINE_LOG_CATEGORY(LogRTSBarrage);

void FTeamWeaponBarrageLog::SwitchOn()
{
	UE_SET_LOG_VERBOSITY(LogRTSBarrage, Verbose);
}

bool FTeamWeaponBarrageLog::GetIsOn()
{
	return UE_LOG_ACTIVE(LogRTSBarrage, Verbose);
}

void FTeamWeaponBarrageLog::Ends(const AActor* Unit, const EAbilityID ActiveCommand, const TCHAR* Place)
{
	if (not GetIsOn() || ActiveCommand != EAbilityID::IdAimAbility)
	{
		return;
	}
	Note(Unit, Place);
}

void FTeamWeaponBarrageLog::Note(const AActor* Unit, const TCHAR* Text)
{
	if (not GetIsOn() || not IsValid(Unit) || not Unit->IsA<ATeamWeaponController>())
	{
		return;
	}
	const UWorld* const World = Unit->GetWorld();
	const double Seconds = World ? World->GetTimeSeconds() : 0.0;
	UE_LOG(LogRTSBarrage, Verbose, TEXT("RTS_BARRAGE time=%.2f crew=%s place=%s"), Seconds, *Unit->GetName(), Text);
}
