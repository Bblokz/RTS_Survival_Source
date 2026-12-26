// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "CoopParisGrowthOutbox.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"

class ACoopParisStatus;
class UPurpleDeathGrowthSubsystem;
struct FCoopParisGrowthPacket;

/**
 * @brief Keeps the growth on the guest's PC the same as on the host's. Live rows go out as they happen; a guest that
 * joins, comes back or misses a row waits for a full state, which the host sends to every new connection and from time
 * to time.
 */
class FCoopParisGrowthLink
{
public:
	FCoopParisGrowthLink() = default;
	~FCoopParisGrowthLink();
	// The growth and the status call back into this object, so it cannot move.
	FCoopParisGrowthLink(const FCoopParisGrowthLink&) = delete;
	FCoopParisGrowthLink& operator=(const FCoopParisGrowthLink&) = delete;

	/** Call once on each PC as soon as the match runs; it finds out by itself which side it is on. */
	void Start(UPurpleDeathGrowthSubsystem& Growth, ACoopParisStatus& Status);

	/**
	 * @brief Host, every frame: sends a full state when it is due.
	 * @param Now Simulation milliseconds.
	 * @param Generation Number of the guest's connection.
	 * @param bIsGuestThere Whether that connection is up.
	 */
	void StepHost(int64 Now, uint32 Generation, bool bIsGuestThere);

	/** Splits a state into packets that fit the net layer; an empty state still makes one packet. */
	static TArray<FCoopParisGrowthPacket> Split(TConstArrayView<uint8> State, uint32 Sequence);

	/** Guest: takes one packet; public for the tests. */
	void Receive(const FCoopParisGrowthPacket& Packet);
	bool GetNeedsState() const { return bM_NeedsState; }

	// What the guest does with the bytes; Start sets them, tests put their own here.
	TFunction<bool(TConstArrayView<uint8>)> ApplyRow;
	TFunction<bool(TConstArrayView<uint8>)> ApplyState;

private:
	struct FRow
	{
		uint32 Sequence = 0;
		TArray<uint8> Bytes;
	};

	// ---- Host ----
	void OnHostRow(TConstArrayView<uint8> Row);
	void QueueState(int64 Now);
	void SendWaiting(int64 Now);
	/** @return Reliable packets under way to the guest; unset while it cannot take any. */
	TOptional<int32> GetPacketsUnderWay() const;

	// ---- Guest ----
	void ReceiveStatePart(const FCoopParisGrowthPacket& Packet);
	void ReceiveRowPart(const FCoopParisGrowthPacket& Packet);
	void ReceiveRow(FRow&& Row);
	void FinishState();
	void AskForState();
	void KeepRow(FRow&& Row);

	TWeakObjectPtr<UPurpleDeathGrowthSubsystem> M_Growth;
	TWeakObjectPtr<ACoopParisStatus> M_Status;
	FDelegateHandle M_RowHandle;
	FDelegateHandle M_PacketHandle;

	FCoopParisGrowthOutbox M_Outbox;
	// Number of the last row that the host's growth made.
	uint32 M_HostSequence = 0;
	bool bM_IsGuestThere = false;
	uint32 M_KnownGeneration = 0;
	int64 M_NextStateAt = 0;
	// States that go out soon after a connection, even without any growth.
	int32 M_RepeatsLeft = 0;

	bool bM_NeedsState = true;
	uint32 M_GuestSequence = 0;
	// The state that is coming in; its parts arrive in order.
	uint32 M_StateSequence = 0;
	int32 M_StatePartCount = 0;
	TArray<TArray<uint8>> M_StateParts;
	// The long row that is coming in.
	FRow M_OpenRow;
	int32 M_OpenRowPartsLeft = 0;
	// Rows that came while the guest waits for a state.
	TArray<FRow> M_KeptRows;
};
