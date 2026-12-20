#pragma once

#include "CoreMinimal.h"
#include "AI/Navigation/NavigationTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

/** @brief Reuse projection buffers only during the initial synchronous co-op wave order. */
struct FCoopWavePath
{
	static inline FCoopWavePath* Active = nullptr;
	TWeakObjectPtr<AActor> Recipient;
	TArray<FNavigationProjectionWork> Points;
	TArray<FNavPathSharedPtr> Paths;

	void Issue(AActor& Actor, TFunctionRef<void()> Move);
	/** @brief Keep the original soldier spread and random draw order on projection failure.
	 * @param Path Private copy of the squad route.
	 * @param Offset Intermediate point spread before randomisation.
	 * @param FinalOffset Fixed endpoint spread.
	 */
	void AddOffsetPath(const FNavPathSharedPtr& Path, const FVector& Offset, const FVector& FinalOffset);
	void Project(UWorld& World);
#if RTS_WITH_MAP_TESTS
	double QueryStart = 0.;
	double SearchStart = 0.;
	double BaseEnd = 0.;
	int32 PathStatus = INDEX_NONE;
	double AssignStart = 0.;
	double AssignEnd = 0.;
#endif
};
