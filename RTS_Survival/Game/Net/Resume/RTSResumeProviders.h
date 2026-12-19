#pragma once

#include "RTSSnapshotReader.h"
#include "RTSSnapshotWriter.h"
#include "RTSControlGrant.h"

class ARTSNetStateChannel;

// Canonical row tags local to a section, never link message identifiers.
namespace RTSResumeRows
{
	constexpr uint8 Slots = 1, Pawn = 2;
	constexpr uint8 Roster = 1, World = 2, Layout = 3;
	constexpr uint8 Result = 1;
	constexpr uint8 Unit = 1, Flight = 2;
	constexpr uint8 Owner = 1, Vision = 2, Mission = 3;
	// Keep the S7 elapsed-time objective alongside the Berlin journal in the same section.
	constexpr uint64 ObjectiveKey = 0, CoopKey = 1;
	constexpr uint8 Pose = 1;
}

/** @brief Adapt S4 bindings, S5 unit and owner facts and S6 sources to the same paused apply contract. */
struct IRTSResumeProviders : IRTSReplicaSection
{
	virtual ERTSApplyResult Capture(ERTSSnapshotSection Section, FRTSSnapshotWriter& Writer) = 0;
	virtual void FenceOrders(bool bClosed) = 0;
	virtual uint32 LastCommitted() const = 0;
	virtual void Rebind(const FRTSControlGrant& Grant) = 0;
	virtual void ResetConnection(uint32 Generation) = 0;

};

struct FRTSResumeMission
{
	uint16 Schema = 0;
	uint32 Revision = 0;
	TArray<uint8> Payload;

	TArray<uint8> Encode() const
	{
		FRTSStartWire Body;
		Body.Put(Schema, 2);
		Body.Put(Revision);
		Body.Put(Payload.Num(), 2);
		Body.Data.Append(Payload);
		return MoveTemp(Body.Data);
	}

	TArray<uint8> WorldRecord() const
	{
		TArray<uint8> Message;
		FRTSNetWorldRecordWire::Begin(Message);
		if (not FRTSNetWorldRecordWire::TryAppendBody(Message, Encode(),
			FRTSNetWorldRecordWire::MaxMessageBytes, RTSResumeWire::Mission))
		{
			return {};
		}
		return Message;
	}

	bool ApplyRecord(const TArray<uint8>& Message)
	{
		TArray<FRTSNetWorldRecord> Records;
		if (not FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Records)
			|| Records.Num() != 1 || Records[0].Kind != RTSResumeWire::Mission)
		{
			return false;
		}
		FRTSStartWire Body;
		Body.Data = MoveTemp(Records[0].Body);
		return Apply(Body);
	}

	bool Apply(FRTSStartWire& Body)
	{
		const uint16 Version = uint16(Body.Read(2));
		const uint32 Serial = Body.Number();
		const int32 Bytes = int32(Body.Read(2));
		constexpr int32 Header = 8;
		if (not Body.bValid || Bytes != Body.Data.Num() - Body.Cursor || Bytes > FRTSNetWorldRecordWire::MaxBodyBytes - Header
			|| (Bytes == 0) != (Serial == 0) || (Version == 0) != (Serial == 0) || Serial < Revision
			|| (Revision && Version != Schema))
		{
			return false;
		}
		TArray<uint8> NewPayload;
		if (Bytes)
		{
			NewPayload.Append(Body.Data.GetData() + Body.Cursor, Bytes);
		}
		if (Serial == Revision && NewPayload != Payload)
		{
			return false;
		}
		Schema = Version;
		Revision = Serial;
		Payload = MoveTemp(NewPayload);
		Body.Cursor += Bytes;
		return true;
	}
};

/** @brief Validate parent dependencies before applying any attachment. */
struct FRTSResumeParents
{
	TMap<uint64, uint64> Parents;
	bool Sort(TArray<uint64>& Order) const
	{
		Order.Reset();
		TSet<uint64> Done;
		TArray<uint64> Keys;
		Parents.GetKeys(Keys);
		Keys.Sort();
		for (const uint64 Key : Keys)
		{
			if (not Append(Key, Done, Order))
			{
				Order.Reset();
				return false;
			}
		}
		return true;
	}

private:
	bool Append(uint64 Key, TSet<uint64>& Done, TArray<uint64>& Order) const
	{
		TArray<uint64> Chain;
		TSet<uint64> Seen;
		while (Key && not Done.Contains(Key))
		{
			const auto* const Parent = Parents.Find(Key);
			if (not Parent || Seen.Contains(Key))
			{
				return false;
			}
			Seen.Add(Key);
			Chain.Add(Key);
			Key = *Parent;
		}
		while (Chain.Num())
		{
			const uint64 Next = Chain.Pop();
			Done.Add(Next);
			Order.Add(Next);
		}
		return true;
	}
};
