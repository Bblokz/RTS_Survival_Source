// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTriggerEditor.h"

/** The ready-made triggers of the Templates button. */
namespace WorldBuilderTriggerTemplates
{
	FText GetName(EWorldBuilderTriggerTemplate Template);
	FText GetHint(EWorldBuilderTriggerTemplate Template);
	/**
	 * @param MakeLine Gives a new statement with things of the map that fit it.
	 * @return One or more triggers, still without ids.
	 */
	TArray<FWorldBuilderTrigger> MakeTriggers(EWorldBuilderTriggerTemplate Template,
	                                          TFunctionRef<FWorldBuilderStatement(EWorldBuilderStatementKind)> MakeLine);
}
