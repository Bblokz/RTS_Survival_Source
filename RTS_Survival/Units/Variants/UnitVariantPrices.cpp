// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UnitVariantPrices.h"

#include "RTS_Survival/Game/Net/Players/RTSOwnerLoadout.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/PlayerUnitVariantManager/PlayerUnitVariantManager.h"
#include "RTS_Survival/Units/Variants/UnitVariantDataAsset.h"
#include "RTS_Survival/Units/Variants/UnitVariantSettings.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace UnitVariantPricesPrivate
{
	/** @return The version this player trains, Base when they have no choice stored. */
	EUnitVariant GetEquippedVariant(const UObject* WorldContextObject, const int32 Owner, const FTrainingOption& Unit)
	{
		if (FRTSPlayers::HasMatchRoles())
		{
			const FRTSOwnerLoadout* const Loadout = FRTSOwnerLoadout::Find(WorldContextObject, Owner);
			return Loadout ? Loadout->Choices.Variant(Unit) : EUnitVariant::Base;
		}
		if (Owner != RTSPlayers::HumanPlayer)
		{
			return EUnitVariant::Base;
		}
		const UPlayerUnitVariantManager* const Manager = FRTS_Statics::GetPlayerUnitVariantManager(WorldContextObject);
		return IsValid(Manager) ? Manager->GetSelectedVariant(Unit) : EUnitVariant::Base;
	}
}

void UnitVariantPrices::ApplyEquipped(const UObject* WorldContextObject, const int32 Owner,
                                      const FTrainingOption& Option, TMap<ERTSResourceType, int32>& InOutCosts)
{
	// The menu lists harvesters as their own type; versions are stored under the tank key.
	const FTrainingOption Unit = Option.UnitType == EAllUnitType::UNType_Harvester
		                             ? FTrainingOption(EAllUnitType::UNType_Tank, Option.SubtypeValue)
		                             : Option;
	if (not UPlayerUnitVariantManager::GetIsUnitTypeSupported(Unit.UnitType))
	{
		return;
	}
	const EUnitVariant Variant = UnitVariantPricesPrivate::GetEquippedVariant(WorldContextObject, Owner, Unit);
	if (Variant == EUnitVariant::Base)
	{
		return;
	}
	const UUnitVariantDataAsset* const Variants = UUnitVariantSettings::Get()->LoadVariantDataAsset();
	if (IsValid(Variants))
	{
		Variants->ApplyVariantPrice(Unit, Variant, InOutCosts);
	}
}
