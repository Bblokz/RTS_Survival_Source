// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"

/** Names and pictures of the kinds of enemy forces, for the panels. */
namespace WorldBuilderGroupTexts
{
	FText GetTypeName(EWorldBuilderGroupType Type);
	/** What the force does, in one sentence. */
	FText GetTypeNote(EWorldBuilderGroupType Type);
	/** @return Name of the button picture, without T_WB_. */
	const TCHAR* GetIcon(EWorldBuilderGroupType Type);
}
