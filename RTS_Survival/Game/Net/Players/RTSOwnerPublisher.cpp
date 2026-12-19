#include "RTSOwnerPublisher.h"

void FRTSOwnerPublisher::EncodeChanges(const FOwnerFrame& Current)
{
	TArray<FOwnerKey> Keys;
	for (const auto& Pair : Current.Values)
	{
		const auto* Old = M_Confirmed.Values.Find(Pair.Key);
		if (bM_Baseline || not Old || *Old != Pair.Value)
		{
			Keys.Add(Pair.Key);
		}
	}
	if (not bM_Baseline)
	{
		for (const auto& Pair : M_Confirmed.Values)
		{
			if (not Current.Values.Contains(Pair.Key))
			{
				Keys.Add(Pair.Key);
			}
		}
	}
	Keys.Sort();
	M_Bytes = FRTSStartWire();
	M_Count = Keys.Num();
	if (not M_Count && not Current.Values.IsEmpty())
	{
		// An accepted no-op still needs a receipt fence.
		Keys.Add(Current.Values.CreateConstIterator().Key());
		++M_Count;
	}
	for (const FOwnerKey& Key : Keys)
	{
		RTSOwnerWire::WriteChange(M_Bytes, Key, Current.Values.Find(Key));
	}
}

bool FRTSOwnerPublisher::Publish(const FOwnerFrame& Current, const bool bForce)
{
	constexpr uint64 IncomeIntervalMs = 100;
	if (Busy() || M_LastRevision == MAX_uint32 || Current.Stamp < M_Confirmed.Stamp
		|| Current.Values.IsEmpty() || Current.Values.Num() > RTSOwnerWire::MaxRows)
	{
		return false;
	}
	if (not bForce && not bM_Baseline && not Current.Changed(M_Confirmed, Current.Stamp - M_Confirmed.Stamp >= IncomeIntervalMs))
	{
		return false;
	}
	EncodeChanges(Current);
	if (not M_Bytes.bValid)
	{
		return false;
	}
	M_Outgoing = Current;
	M_Outgoing.Revision = ++M_LastRevision;
	M_Hash = M_Outgoing.Digest();
	M_Next = 0;
	return true;
}

bool FRTSOwnerPublisher::Next(FOwnerPacket& Packet)
{
	using namespace RTSOwnerWire;
	if (M_Next == INDEX_NONE)
	{
		return false;
	}
	Packet = FOwnerPacket();
	auto& Body = Packet.Body;
	const int32 Parts = FMath::DivideAndRoundUp(M_Bytes.Data.Num(), Chunk);
	Body.Put(M_Outgoing.Revision);
	if (M_Next == 0)
	{
		Packet.Kind = bM_Baseline ? Begin : Delta;
		Body.Put(FRTSMatchSlots::Guest, 1);
		Body.Put(bM_Baseline ? 0 : M_Confirmed.Revision);
		Body.Put(M_Outgoing.Stamp, 8);
		Body.Put(M_Count);
		Body.Put(M_Bytes.Data.Num());
		Body.Put(Parts, 2);
		++M_Next;
		return true;
	}
	if (M_Next <= Parts)
	{
		Packet.Kind = Rows;
		const int32 Offset = (M_Next - 1) * Chunk;
		Body.Put(M_Next - 1, 2);
		Body.Put(Parts, 2);
		Body.Data.Append(M_Bytes.Data.GetData() + Offset, FMath::Min(Chunk, M_Bytes.Data.Num() - Offset));
		++M_Next;
		return true;
	}
	Packet.Kind = End;
	Body.PutText(M_Hash);
	M_Next = INDEX_NONE;
	return true;
}

bool FRTSOwnerPublisher::Reply(const ERTSControl Kind, FRTSStartWire& Body)
{
	const uint32 Revision = Body.Number();
	if (not Busy() || M_Next != INDEX_NONE || not RTSOwnerWire::Handles(Kind, true))
	{
		return false;
	}
	if (Kind == RTSOwnerWire::Need)
	{
		if (bM_Baseline || M_Outgoing.Stamp < M_NextRepairStamp || Revision != M_Confirmed.Revision || not Body.Complete())
		{
			return false;
		}
		constexpr uint64 RepairIntervalMs = 1000;
		M_NextRepairStamp = M_Outgoing.Stamp + RepairIntervalMs;
		++M_Repairs;
		bM_Baseline = true;
		M_Outgoing = FOwnerFrame();
		return true;
	}
	// Compare canonical bytes, including text length. Never decode guest-supplied strings.
	FRTSStartWire Expected;
	Expected.PutText(M_Hash);
	if (not Body.bValid || Revision != M_Outgoing.Revision || Body.Data.Num() - Body.Cursor != Expected.Data.Num()
		|| FMemory::Memcmp(Body.Data.GetData() + Body.Cursor, Expected.Data.GetData(), Expected.Data.Num()) != 0)
	{
		return false;
	}
	Body.Cursor = Body.Data.Num();
	M_Confirmed = MoveTemp(M_Outgoing);
	M_Outgoing = FOwnerFrame();
	bM_Baseline = false;
	return true;
}
