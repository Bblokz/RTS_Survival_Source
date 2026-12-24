// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderMatchRules;
struct FWorldBuilderMission;

/** What later games added to the objectives of a map file; maps without these parts keep the defaults. */
namespace WorldBuilderObjectiveFile
{
	/**
	 * @brief Reads or writes the descriptions, the bonus marks and what is special about triggers that decide an objective.
	 * Read it after the objectives and the triggers; fails the archive when a file holds something impossible.
	 */
	void SerializeDetails(FArchive& Archive, FWorldBuilderMission& Mission);
	void SerializeRules(FArchive& Archive, FWorldBuilderMatchRules& Rules);
}
