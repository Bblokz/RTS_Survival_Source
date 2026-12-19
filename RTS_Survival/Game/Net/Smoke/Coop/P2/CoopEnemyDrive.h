#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
struct FCoopEnemySample
{
	// Reader values at the requested simulation cut, reconstructed locally on each peer.
	int32 Phase = 0;
	int32 Cause = 0;
	int64 AlarmMs = 0;
	int32 Transitions = 0;
	int32 Controllers = 0;
	int32 Gameplay = 0;
	int32 Early = 0;
	int32 Errors = 0;
	uint32 Roster = 0;
	int32 Trained = 0;
	int32 Built = 0;
	int32 Outbound = 0;
	int32 FirstChecks = 0;
	int32 SecondChecks = 0;
	int64 CheckMs = 0;
	int32 Survivors = 0;
	int32 Adopted = 0;
	int32 Duplicate = 0;
	int32 LateOrders = 0;
	int32 RecruitedAttacks = 0;
	int32 FreezeDelta = 0;
	int32 Planes = 0;
	int32 Wave = 0;
	int32 First = 0;
	int32 Second = 0;
	int32 Pending = 0;
	int32 Overflow = 0;
	int32 Followups = 0;
	int32 Leaks = 0;
	int32 AfterFactory = 0;
};

struct FCoopEnemyDrive
{
	FString Case;
	FString Variant;
	FString Run;
	bool bHost = false;
	uint32 Round = 1;
	uint32 Generation = 1;
	int32 Action = 0;
	int32 Sequence = 0;

	// Uses the shared small-map fixture's actual order, unit and S7 controls.
	TFunction<void(FName,FString)> Inject;
	TFunction<TOptional<FCoopEnemySample>(int64)> Read;
	void Step(int64 Ms, uint64 Tick);
	void ObserveHost(FCoopEnemySample& Sample) const;
	void Emit(int64 Cut, uint64 Tick, const FCoopEnemySample& Sample);
};
#endif
