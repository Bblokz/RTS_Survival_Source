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

	static inline thread_local uint64 Peak[Count] = {};
	static inline thread_local const char* Cause[Count] = {};

	FCoopCostScope(const ECoopCost Category, const char* Function)
		: M_Parent(Current), M_Category(Category), M_Function(Function), M_Start(FPlatformTime::Cycles64())
	{
		Current = this;
	}

	~FCoopCostScope()
	{
		const uint64 Elapsed = FPlatformTime::Cycles64() - M_Start;
		if (M_Category != ECoopCost::Harness)
		{
			const int32 Index = int32(M_Category);
			const uint64 Exclusive = Elapsed - M_Children;
			Cycles[Index] += Exclusive;
			if (Exclusive > Peak[Index])
			{
				Peak[Index] = Exclusive;
				Cause[Index] = M_Function;
			}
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
	const char* const M_Function;
	const uint64 M_Start;
	uint64 M_Children = 0;
};
#define RTS_COOP_COST(Category) FCoopCostScope PREPROCESSOR_JOIN(CoopCostScope, __LINE__)(ECoopCost::Category, __func__)
#else
#define RTS_COOP_COST(Category)
#endif
