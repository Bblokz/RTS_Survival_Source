// Copyright (C) Bas Blokzijl - All rights reserved.

#include "NetAbilityLooks.h"

#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"

UGlobalAbility* UNetAbilityLooks::FindOrCopy(const EGlobalAbility Type)
{
	if (const TObjectPtr<UGlobalAbility>* const Existing = M_Copies.Find(Type))
	{
		return Existing->Get();
	}
	// Already in memory: the startup assets of a match contain the ability data asset.
	const auto* const Templates = GetDefault<URTSGlobalAbilitySettings>()->GlobalAbilityDataAsset.LoadSynchronous();
	const UGlobalAbility* const Template = IsValid(Templates) ? Templates->FindAbilityTemplate(Type) : nullptr;
	// This subsystem as the outer gives the copy its world; without a world it can spawn nothing.
	UGlobalAbility* const Copy = IsValid(Template) ? DuplicateObject<UGlobalAbility>(Template, this) : nullptr;
	// A missing template is remembered too, so a barrage does not search for it on every salvo.
	M_Copies.Add(Type, Copy);
	return Copy;
}

bool UNetAbilityLooks::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
