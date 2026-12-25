// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderStrikeAbilities.h"

#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

EGlobalAbility WorldBuilderStrikeAbilities::Get(const EWorldBuilderStrike Strike, const bool bIsSoviet)
{
	switch (Strike)
	{
	case EWorldBuilderStrike::ReconFlight:
		return bIsSoviet ? EGlobalAbility::GA_SovietReconFlight : EGlobalAbility::GA_GerReconFlight;
	case EWorldBuilderStrike::Strafing:
		return bIsSoviet ? EGlobalAbility::GA_2xIl2Strafing : EGlobalAbility::GA_2xBf110Strafing;
	case EWorldBuilderStrike::GroundAttack:
		return bIsSoviet ? EGlobalAbility::GA_4xPE2Strafing : EGlobalAbility::GA_3xJu87Strafing;
	case EWorldBuilderStrike::CarpetBombing:
		return bIsSoviet ? EGlobalAbility::GA_HeavyCarpet_PE8_500Gr : EGlobalAbility::GA_HeavyCarpet_Ju390B_250Gr;
	case EWorldBuilderStrike::Barrage:
		return EGlobalAbility::GA_Barrage;
	case EWorldBuilderStrike::LargeBarrage:
		return EGlobalAbility::GA_LargeBarrage;
	case EWorldBuilderStrike::RadixiteRocket:
		return bIsSoviet ? EGlobalAbility::GA_SovietRadixiteNuke : EGlobalAbility::GA_GerRadixiteNuke;
	case EWorldBuilderStrike::Minefield:
		return bIsSoviet ? EGlobalAbility::GA_SovietAirMinefield : EGlobalAbility::GA_GerAirMinefield;
	case EWorldBuilderStrike::FlareCurtain:
		return bIsSoviet ? EGlobalAbility::GA_None : EGlobalAbility::GA_GerFlareCurtain;
	case EWorldBuilderStrike::FireBarrage:
		return bIsSoviet ? EGlobalAbility::GA_None : EGlobalAbility::GA_GerFireBarrage;
	case EWorldBuilderStrike::Paratroopers:
		return bIsSoviet ? EGlobalAbility::GA_SovietParatroopers : EGlobalAbility::GA_GerParatroopers;
	default:
		return EGlobalAbility::GA_None;
	}
}

UGlobalAbility* WorldBuilderStrikeAbilities::Copy(const EGlobalAbility Type)
{
	const URTSGlobalAbilitySettings* const Settings = GetDefault<URTSGlobalAbilitySettings>();
	UGlobalAbilitySetDataAsset* const Set = IsValid(Settings) ? Settings->GlobalAbilityDataAsset.LoadSynchronous() : nullptr;
	return IsValid(Set) && Set->FindAbilityTemplate(Type) ? Set->GetGLobalAbilityForTypeAsCopyFromTemplate(Type).Get() : nullptr;
}
