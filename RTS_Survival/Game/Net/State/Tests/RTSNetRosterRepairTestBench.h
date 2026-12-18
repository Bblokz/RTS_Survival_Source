// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSoldierTable.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Game/Net/State/RTSNetHeldSoldierBatches.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"
#include "RTS_Survival/Game/Net/State/RTSNetRosterResync.h"
#include "RTS_Survival/Game/Net/State/RTSNetSquadRoster.h"

#if WITH_DEV_AUTOMATION_TESTS

/** What the roster repair tests share: one soldier in a sender, and one squad in a host roster with its client. */
namespace RTSNetRosterRepairTestsPrivate
{
	constexpr uint32 StampMs = 5000;
	constexpr double StampSeconds = 5.0;
	constexpr double RoundTripSeconds = 0.05;
	// Where the soldier of the tests stands when a batch must be told from another.
	constexpr double FirstX = 100.0;
	constexpr double SecondX = 700.0;
	const TCHAR* const RiflemanPath = TEXT("/Game/Units/Rifleman.Rifleman_C");

	inline FRTSNetSquadSlotId MakeSlotId(const uint32 SquadId, const uint8 Slot)
	{
		FRTSNetSquadSlotId SlotId;
		SlotId.SquadId = SquadId;
		SlotId.Slot = Slot;
		return SlotId;
	}

	/** Appends one entry: a soldier that stands at X. */
	inline bool AppendStanding(TArray<uint8>& InOutBytes, const FRTSNetSquadSlotId SlotId, const double X, const uint16 Sequence,
	                    const FRTSWirePositionGrid& Grid)
	{
		FRTSMoveKeyframe Keyframe;
		Keyframe.TimeSeconds = StampSeconds;
		Keyframe.Position = FVector(X, 200.0, 40.0);
		FRTSMovePrediction Prediction;
		Prediction.Sequence = Sequence;
		Prediction.AddKeyframe(Keyframe);
		uint8 EntryBytes[FRTSNetMoveEntry::MaxEntryBytes] = {};
		const int32 NumEntryBytes = FRTSNetMoveEntry::Write(SlotId.ToUnitId(), Prediction, Grid, StampMs, EntryBytes);
		InOutBytes.Append(EntryBytes, FMath::Max(NumEntryBytes, 0));
		return NumEntryBytes > 0;
	}

	/** What a soldier batch holds behind its header: the byte of its roster generation, then one standing soldier. */
	inline TArray<uint8> MakeBatch(const uint32 Generation, const FRTSNetSquadSlotId SlotId, const double X, const uint16 Sequence,
	                        const FRTSWirePositionGrid& Grid)
	{
		TArray<uint8> Bytes;
		Bytes.Add(FRTSNetRosterGeneration::ToWire(Generation));
		AppendStanding(Bytes, SlotId, X, Sequence, Grid);
		return Bytes;
	}

	inline bool GetHasKeyframeAt(const FRTSNetClientSoldierTable& Table, const FRTSNetSquadSlotId SlotId, const double X)
	{
		const int32 Index = Table.FindIndex(SlotId);
		if (Index == INDEX_NONE)
		{
			return false;
		}
		const FRTSMoveSample Sample = Table.GetSoldier(Index).Timeline.Evaluate(StampSeconds);
		return Sample.bIsValid && Sample.Position.X == X;
	}

	/** Keeps every entry of every batch a sender's pass sends, with the batch it went out in. */
	struct FEntrySink final : IRTSNetMoveBatchSink
	{
		struct FSentEntry
		{
			TArray<uint8> Bytes;
			uint32 StampMs = 0;
			uint16 BatchNumber = 0;
		};

		virtual void BeginMoveBatch(const uint32 HostStampMs) override
		{
			M_OpenStampMs = HostStampMs;
			M_OpenEntries.Reset();
		}

		virtual bool TryAppendMoveEntry(const uint8* EntryBytes, const int32 NumEntryBytes) override
		{
			M_OpenEntries.AddDefaulted_GetRef().Append(EntryBytes, NumEntryBytes);
			return true;
		}

		virtual bool TrySendMoveBatch(uint16& OutBatchNumber) override
		{
			OutBatchNumber = ++LastBatchNumber;
			for (const TArray<uint8>& EntryBytes : M_OpenEntries)
			{
				FSentEntry& Entry = Entries.AddDefaulted_GetRef();
				Entry.Bytes = EntryBytes;
				Entry.StampMs = M_OpenStampMs;
				Entry.BatchNumber = OutBatchNumber;
			}
			return true;
		}

		TArray<FSentEntry> Entries;
		uint16 LastBatchNumber = 0;

	private:
		TArray<TArray<uint8>> M_OpenEntries;
		uint32 M_OpenStampMs = 0;
	};

	/** One soldier in a sender, and the entries the sender sends for it. */
	struct FSoldierSendBench
	{
		FRTSNetMoveSender Sender;
		FEntrySink Sink;
		FRTSWirePositionGrid Grid;
		FRTSNetUnitId UnitId = MakeSlotId(1, 0).ToUnitId();
		double NowSeconds = 1.0;

		FSoldierSendBench()
		{
			FRTSNetWireSetup().MakeGrid(Grid);
			Sender.SetWireGrid(Grid);
		}

		/** Sends the soldier as standing at X in a pass one second after the last. */
		void SendStandingAt(const double X)
		{
			FRTSUnitMoveState Standing;
			Standing.Position = FVector(X, 200.0, 40.0);
			Standing.TimeSeconds = NowSeconds;
			Sender.BeginFrame();
			Sender.SetUnitState(UnitId, Standing);
			Sender.RunPass(NowSeconds, Sink);
			NowSeconds += 1.0;
		}

		/** @return What the timeline made of the last entry sent; RejectedInvalid when it cannot be read. */
		ERTSPredictionApplyResult ApplyLastEntry(FRTSMoveTimeline& Timeline, uint8* OutEpoch = nullptr) const
		{
			if (Sink.Entries.IsEmpty())
			{
				return ERTSPredictionApplyResult::RejectedInvalid;
			}
			const FEntrySink::FSentEntry& Entry = Sink.Entries.Last();
			FRTSNetUnitId ReadUnitId;
			FRTSMovePrediction Prediction;
			int32 NumBytesRead = 0;
			if (not FRTSNetMoveEntry::TryRead(Entry.Bytes.GetData(), Entry.Bytes.Num(), Grid, Entry.StampMs, ReadUnitId,
			                                  Prediction, NumBytesRead))
			{
				return ERTSPredictionApplyResult::RejectedInvalid;
			}
			if (OutEpoch != nullptr)
			{
				*OutEpoch = Prediction.Epoch;
			}
			return Timeline.ApplyPrediction(Prediction, Prediction.Keyframes[0].TimeSeconds);
		}
	};

	/** A host roster with one squad of one soldier, and a client that takes the messages the test hands it. */
	struct FRosterBench
	{
		FRTSNetHostRoster Host;
		FRTSNetClientSquads Client;
		FRTSWirePositionGrid Grid;
		TArray<uint8> Message;
		uint32 SquadId = 0;
		uint8 Slot = 0;
		double HostSeconds = 0.0;

		FRosterBench()
		{
			const FRTSNetWireSetup Setup;
			Setup.MakeGrid(Grid);
			Client.SetWireSetup(Setup);
			FRTSNetRosterSquadKey Key;
			Key.NetId = 77;
			SquadId = Host.AddSquad(Key, 1, HostSeconds);
			Host.TryAddSoldier(SquadId, RiflemanPath, HostSeconds, Slot);
		}

		FRTSNetSquadSlotId GetSlotId() const { return MakeSlotId(SquadId, Slot); }

		/** @return Whether the host had a message to build; it is in Message then, and counted by the host. */
		bool Build()
		{
			HostSeconds += 1.0;
			return Host.BuildMessage(Message, HostSeconds);
		}

		bool Deliver() { return Client.ReadRosterMessage(Message.GetData(), Message.Num()); }

		/** Builds and delivers every message the host owes. @return How many. */
		int32 BuildAndDeliverAll()
		{
			int32 NumMessages = 0;
			while (Build())
			{
				Deliver();
				++NumMessages;
			}
			return NumMessages;
		}

		/** A batch built under the host's generation of now, with the soldier at X. */
		bool ReadBatch(const double X, const uint16 Sequence)
		{
			const TArray<uint8> Batch = MakeBatch(Host.GetGeneration(), GetSlotId(), X, Sequence, Grid);
			return Client.ReadMoveBatch(Batch.GetData(), Batch.Num(), 1, StampMs);
		}
	};
}

#endif
