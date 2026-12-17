// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Misc/OutputDevice.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

/** Warnings and errors one log category wrote. */
struct FRTSNetSmokeCategoryCounts
{
	int32 Errors = 0;
	int32 Warnings = 0;
};

/**
 * @brief Counts what this process writes to its log while the net smoke test runs: errors and warnings per log
 * category, and failed ensures. Add it to GLog; the log calls it from whichever thread writes a line.
 */
class FRTSNetSmokeLogCounter final : public FOutputDevice
{
public:
	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override;
	virtual bool CanBeUsedOnAnyThread() const override { return true; }
	virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

	/** @brief Copies the counts so far; sorted with the most errors first. */
	void GetCounts(TArray<TPair<FName, FRTSNetSmokeCategoryCounts>>& OutPerCategory, int32& OutErrors,
	               int32& OutWarnings, int32& OutEnsures) const;

private:
	mutable FCriticalSection M_Lock;
	TMap<FName, FRTSNetSmokeCategoryCounts> M_PerCategory;
	int32 M_Errors = 0;
	int32 M_Warnings = 0;
	int32 M_Ensures = 0;
};

#endif // RTS_WITH_MAP_TESTS
