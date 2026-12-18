// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "UObject/ObjectKey.h"

struct FRTSNetDeparture
{
	FRTSNetAddress Address;
	int64 Since = 0;
	int64 Until = 0;
	TWeakObjectPtr<AActor> Actor;

	bool Matches(const FRTSNetAddress Query, const int64 Generation) const
	{
		return Query.Key() == Address.Key() && (Address.Kind != ERTSNetAddressKind::Soldier
			|| (Generation >= Since && Generation < Until));
	}
};

struct FRTSNetDeathLedger
{
	static constexpr float PawnTailSeconds = 0.7f;
	static FRTSNetDeathLedger* Get(const UWorld* World);
	static bool Hold(AActor& Actor, FRTSNetAddress Address, int64 Since = 0, int64 Until = 0);
	bool Retain(AActor& Actor, FRTSNetAddress Address, int64 Since, int64 Until);
	static void Hide(AActor& Actor);
	static void RememberPawn(AActor& Actor, const class UNetConnection* Connection);
	static void FinishTornOff(AActor& Actor);
	void ReleasePawn(uint64 Key, AActor* Actor);
	// A tear-off may unmap the GUID before the buffered death reaches the render clock.
	TMap<uint64, TWeakObjectPtr<AActor>> SeenPawns;
	TSet<uint64> ClosedPawns;
	bool MissingPawnIsGone(const FRTSNetAddress Address) const
	{
		return SeenPawns.Contains(Address.Id) || ClosedPawns.Contains(Address.Key());
	}
	bool MissingRuntimeIsGone(const FRTSNetAddress Address) const
	{
		// DeathExpected shares the ordered feed with the earlier spawn.
		return Expected.Contains(Address.Key());
	}
	void Expect(const uint64 Address)
	{
		if (not M_Played.Contains(Address))
		{
			Expected.Add(Address);
		}
	}
	AActor* FindDeathBody(const FRTSNetEvent& Event) const;
	void Begin(AActor& Actor, FRTSNetAddress Address);
	void Complete(FRTSNetAddress Address);
	void ShowOrHold(AActor& Copy, const FRTSNetDressingBlock& Block);
	int32 Waiting() const;
	bool IsSoldierDeathBody(const AActor& Actor) const;
	TSet<uint64> Expected;
	TMap<FObjectKey, double> ShowAfter;
	TMap<FObjectKey, FRTSNetDressingBlock> Dressing;
	TMap<FObjectKey, ERTSNetAddressKind> Playing;
	TSet<FObjectKey> Stopped;
	TArray<FRTSNetDeparture> Departed;
private:
	friend struct FRTSNetSmokeFight;
	struct FWreck
	{
		TWeakObjectPtr<AActor> Copy;
		FRTSNetDressingBlock Block;
	};
	TArray<FWreck> M_Hidden;
	TSet<uint64> M_Played;
};

struct FRTSNetWreckWire
{
	static bool Append(const AActor& Actor, TArray<uint8>& Extra);
	static bool Pack(const FRTSNetDressingBlock& Block, TArray<uint8>& Extra);
	static int32 Read(TConstArrayView<uint8> Extra, FRTSNetDressingBlock& Block);
};
