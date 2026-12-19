#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "CoreMinimal.h"

enum class ECoopCost : uint8
{
	Mission, Policy, Patrol, Wave, Supply, Film, Replication, Count, Harness = Count
};

/** @brief Attribute nested game-thread work exclusively to its innermost category. */
class FCoopCostScope
{
public:
	static constexpr int32 Count = int32(ECoopCost::Count);
	static inline thread_local uint64 Cycles[Count] = {};

	explicit FCoopCostScope(const ECoopCost Category)
		: M_Parent(Current), M_Category(Category), M_Start(FPlatformTime::Cycles64())
	{
		Current = this;
	}

	~FCoopCostScope()
	{
		const uint64 Elapsed = FPlatformTime::Cycles64() - M_Start;
		if (M_Category != ECoopCost::Harness)
		{
			Cycles[int32(M_Category)] += Elapsed - M_Children;
		}
		Current = M_Parent;
		if (Current)
		{
			Current->M_Children += Elapsed;
		}
	}

private:
	static inline thread_local FCoopCostScope* Current = nullptr;
	FCoopCostScope* const M_Parent;
	const ECoopCost M_Category;
	const uint64 M_Start;
	uint64 M_Children = 0;
};
#define RTS_COOP_COST(Category) FCoopCostScope PREPROCESSOR_JOIN(CoopCostScope, __LINE__)(ECoopCost::Category)
#else
#define RTS_COOP_COST(Category)
#endif
