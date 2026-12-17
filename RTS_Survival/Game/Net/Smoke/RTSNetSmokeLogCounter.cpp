// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeLogCounter.h"

#if RTS_WITH_MAP_TESTS

#include "Misc/CString.h"
#include "Misc/ScopeLock.h"

namespace RTSNetSmokeLogCounterPrivate
{
	// How the engine starts the first log line of a failed ensure.
	const TCHAR* const EnsureLineStart = TEXT("Ensure condition failed");
}

void FRTSNetSmokeLogCounter::Serialize(const TCHAR* Message, const ELogVerbosity::Type Verbosity,
                                       const FName& Category)
{
	const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
	if (Level > ELogVerbosity::Warning || Level == ELogVerbosity::NoLogging)
	{
		return;
	}
	const bool bIsEnsure = Message != nullptr && FCString::Strstr(Message, RTSNetSmokeLogCounterPrivate::EnsureLineStart)
		== Message;
	FScopeLock Lock(&M_Lock);
	FRTSNetSmokeCategoryCounts& Counts = M_PerCategory.FindOrAdd(Category);
	// The engine reports an ensure as an error, or as a warning where ensures are set to be no errors.
	M_Ensures += bIsEnsure ? 1 : 0;
	if (Level == ELogVerbosity::Warning)
	{
		++Counts.Warnings;
		++M_Warnings;
		return;
	}
	++Counts.Errors;
	++M_Errors;
}

void FRTSNetSmokeLogCounter::GetCounts(TArray<TPair<FName, FRTSNetSmokeCategoryCounts>>& OutPerCategory,
                                       int32& OutErrors, int32& OutWarnings, int32& OutEnsures) const
{
	FScopeLock Lock(&M_Lock);
	OutPerCategory.Reset();
	for (const TPair<FName, FRTSNetSmokeCategoryCounts>& Pair : M_PerCategory)
	{
		OutPerCategory.Add(Pair);
	}
	OutPerCategory.Sort([](const TPair<FName, FRTSNetSmokeCategoryCounts>& Left,
	                       const TPair<FName, FRTSNetSmokeCategoryCounts>& Right)
	{
		if (Left.Value.Errors != Right.Value.Errors)
		{
			return Left.Value.Errors > Right.Value.Errors;
		}
		if (Left.Value.Warnings != Right.Value.Warnings)
		{
			return Left.Value.Warnings > Right.Value.Warnings;
		}
		return Left.Key.LexicalLess(Right.Key);
	});
	OutErrors = M_Errors;
	OutWarnings = M_Warnings;
	OutEnsures = M_Ensures;
}

#endif // RTS_WITH_MAP_TESTS
