#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "CoopMatchContext.h"
#if RTS_WITH_MAP_TESTS

/** @brief Exercise the host journal and local readers on the small map without authored Berlin assets. */
struct FCoopFixture
{
	TSharedPtr<struct FCoopLoadDrive> Load;
	FString Case;
	FString Run;
	FString Hash;
	FCoopMissionJournal Journal;
	FCoopBerlinAlarm Alarm;
	FCoopUnitClaims Claims;
	FCoopSupplyQueue Queue;
	TWeakObjectPtr<AActor> Bases[2];
	TArray<TWeakObjectPtr<class USupplyTruckComponent>> Trucks;
	FVector Anchor = FVector::ZeroVector;
	uint64 Patrol = 0;
	uint32 Count = 0;
	uint32 Progress = 0;
	uint32 Target = 0;
	uint32 Observed = 0;
	uint32 StartMs = 0;
	uint32 HoldMs = 0;
	// Cache the journal inputs so an idle frame never rebuilds the stage and objective arrays.
	TArray<uint32, TInlineAllocator<16>> PublishedInputs;
	bool bSent = false;
	bool bSpawned = false;
	bool bStandingDown = false;
	static bool Requested();
	bool Release(FCoopMatchContext& Context, UWorld& World, const FRTSCoopMatchSetup& Setup);
	bool Advance(FCoopMatchContext& Context, CoopMissionWire::FParts& Batch);
	bool Spawn(FCoopMatchContext& Context);
	bool SpawnPatrol(UWorld& World);
	bool PrepareTruck(UWorld& World);
	bool DispatchTruck();
	bool Update(FCoopMatchContext& Context, uint32 Time);
	bool Publish(FCoopMatchContext& Context, uint32 Time);
	void Pump(FCoopMatchContext& Context);
	void LogCut(const FCoopMatchContext& Context, const FCoopMissionCut& Cut) const;
};
#endif
