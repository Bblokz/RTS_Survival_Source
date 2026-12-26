// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderAutosave.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "WorldBuilderEditor.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderAutosave, Log, All);

bool FWorldBuilderAutosave::Tick(UWorldBuilderEditor& Editor, FWorldBuilderRecovery& Recovery, const double Now)
{
	if (not Editor.GetIsReady() || not Editor.GetHasUnsavedChanges())
	{
		// Saving took the copy away, so the next change needs a new one.
		M_DueSeconds.Reset();
		M_WrittenCount.Reset();
		return false;
	}
	const bool bHasAll = M_WrittenCount.IsSet() && M_WrittenCount.GetValue() == Editor.GetChangeCount();
	if (bHasAll && not Recovery.GetHasFailed())
	{
		return false;
	}
	if (not M_DueSeconds.IsSet())
	{
		M_DueSeconds = Now + IntervalSeconds;
	}
	if (Now < M_DueSeconds.GetValue() || Editor.GetIsInStroke() || Recovery.GetIsWriting())
	{
		return false;
	}
	const double StartSeconds = FPlatformTime::Seconds();
	Recovery.Write(Editor.CopyDocument());
	M_WrittenCount = Editor.GetChangeCount();
	M_DueSeconds.Reset();
	constexpr double Thousand = 1000.0;
	// Only this part holds up the game; the file is made on another thread.
	UE_LOG(LogWorldBuilderAutosave, Display, TEXT("RTS_WORLDBUILDER recovery copy took the map in %.1f ms"),
	       (FPlatformTime::Seconds() - StartSeconds) * Thousand);
	return true;
}
