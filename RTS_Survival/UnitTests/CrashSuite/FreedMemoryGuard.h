// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "CrashSuiteBuild.h"

#if RTS_WITH_CRASH_SUITE

namespace RTSCrashSuite
{
	/**
	 * @brief Makes stale pointers fail at once: freed memory is overwritten, and what a garbage collection frees is held
	 * back for a while so no new object can take its place. IsValid on a freed object then faults instead of passing.
	 * Far cheaper than -stompmalloc, which needs twice the memory and several times the time.
	 */
	class FFreedMemoryGuard
	{
	public:
		static void Install();

		/** Must be called before the process exits: the allocator outlives this module. */
		static void Uninstall();

		/** Full purge whose freed blocks are held back. */
		static void CollectGarbageGuarded();
	};
}

#endif // RTS_WITH_CRASH_SUITE
