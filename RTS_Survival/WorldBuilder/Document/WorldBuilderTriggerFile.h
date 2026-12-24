// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderStatement.h"

struct FWorldBuilderMission;

/** How the triggers of a map stand in its file. Read them after the points, forces and objectives that they name. */
namespace WorldBuilderTriggerFile
{
	/** Reads or writes the triggers and their folders; fails the archive when a file holds something impossible. */
	void Serialize(FArchive& Archive, FWorldBuilderMission& Mission);
	/** Reads the triggers of maps from before the trigger editor, which had one cause and a fixed set of results. */
	void ReadOld(FArchive& Archive, FWorldBuilderMission& Mission);

	// For the parts of triggers that stand elsewhere in the file.
	/**
	 * Reads or writes one list of a trigger; fails the archive when a statement does not have this role, or when an
	 * If/Then/Else in a list of actions is not whole (WorldBuilderBlocks::GetIsRight).
	 */
	void SerializeStatements(FArchive& Archive, TArray<FWorldBuilderStatement>& Statements, EWorldBuilderStatementRole Role);
	/** Reads or writes a text and cuts it off at a length. */
	void SerializeText(FArchive& Archive, FString& Text, int32 MaxLength);
}
