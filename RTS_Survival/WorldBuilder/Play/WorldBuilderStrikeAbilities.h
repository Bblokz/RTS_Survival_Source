// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"

class UGlobalAbility;
enum class EWorldBuilderStrike : uint8;

/** The abilities of the game behind the strikes that triggers call and give away. */
namespace WorldBuilderStrikeAbilities
{
	/** @return GA_None for a strike that the army does not have, and for the freeze strike, which is no ability. */
	EGlobalAbility Get(EWorldBuilderStrike Strike, bool bIsSoviet);
	/** @return A copy of the ability that nobody holds yet, or null when the game has none. */
	UGlobalAbility* Copy(EGlobalAbility Type);
}
