// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderMission.h"

/** The words for objectives, shared by the builder, the mission plates and the list of a co-op match. */
namespace WorldBuilderObjectiveTexts
{
	/** @return The name of a kind on its button. */
	FText GetKindName(EWorldBuilderObjectiveKind Kind);
	/** @return What the maker of a map must know about the kind. */
	FText GetKindNote(EWorldBuilderObjectiveKind Kind);
	/** @return The text that a new objective of this kind starts with. */
	FText MakeTitle(EWorldBuilderObjectiveKind Kind, int32 Number);
	/** @return A title for this kind that no objective has yet, with this number when that is free. */
	FString MakeFreeTitle(const FWorldBuilderMission& Mission, EWorldBuilderObjectiveKind Kind, int32 Number);
	/** @return Whether the title was made for the objective, with any number, and not written by the player. */
	bool GetHasMadeTitle(const FWorldBuilderObjective& Objective);
	/** @return What the player must do, for the plate in the match. */
	FText GetRule(const FWorldBuilderObjective& Objective, const FWorldBuilderMission& Mission);
	/** @param Index Place of the objective in the list. @return What a match calls it; never empty. */
	FText GetTitle(const FWorldBuilderMission& Mission, int32 Index);
	/**
	 * @brief Says how far an objective is.
	 * @param Left Its number of FWorldBuilderObjectiveProgress.
	 * @return For example "3 left" or "4:20 left"; empty when there is nothing to count.
	 */
	FText GetProgress(const FWorldBuilderObjective& Objective, int32 Left);
}
