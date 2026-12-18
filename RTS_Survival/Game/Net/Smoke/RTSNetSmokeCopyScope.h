// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
class AActor;
class UWorld;

/** @brief Audit synchronous copy code, including actors that disappear before gate 5 takes its census. */
class FRTSNetSmokeCopyScope
{
public:
	FRTSNetSmokeCopyScope(UWorld& World, const AActor* Copy);
	~FRTSNetSmokeCopyScope();
	void SetCopy(const AActor& Copy);
	/**
	 * @brief Distinguish authored parts from local actors linked to a copy after construction.
	 * @param Actor Local actor under review.
	 * @param Carrier Root of its attachment chain.
	 * @param Copies Actual table of host-directed copies.
	 * @param AllowedCount Copies and authored parts found.
	 * @param ViolationsCount Unexpected actors found.
	 * @return True when the copy check handled this actor.
	 */
	static bool JudgeActor(const AActor& Actor, const AActor& Carrier, const TSet<const AActor*>& Copies,
	                       int32& AllowedCount, int32& ViolationsCount);
	static const AActor& GetCarrierOfActor(const AActor& Actor);
	static bool IsPart(const AActor& Actor, const AActor& Copy);
	static int32 Count(const UWorld& World);
	static bool IsExpectedRemoval(const AActor& Actor);

private:
	struct FEvents;
	TSharedPtr<FEvents> M_Events;
	TWeakObjectPtr<UWorld> M_World;
	FDelegateHandle M_Spawn;
	FDelegateHandle M_Destroy;
};
#endif
