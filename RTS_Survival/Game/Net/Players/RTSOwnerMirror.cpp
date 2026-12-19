#include "RTSOwnerMirror.h"

bool FRTSOwnerMirror::AcceptNotice(const FOwnerNotice& Notice, const uint64 Now)
{
	if (Notice.Id <= M_LastNotice)
	{
		return false;
	}
	M_LastNotice = Notice.Id;
	return Notice.Expiry > Now;
}

bool FRTSOwnerMirror::Receive(const ERTSControl Kind, FRTSStartWire& Body, TOptional<FOwnerPacket>& Reply)
{
	using namespace RTSOwnerWire;
	Reply.Reset();
	const uint32 Revision = Body.Number();
	if (not Revision || not Handles(Kind, false) || Kind == Notice)
	{
		return false;
	}
	if (Revision <= M_Current.Revision)
	{
		Body.Cursor = Body.Data.Num();
		return true;
	}
	if (Kind == Begin || Kind == Delta)
	{
		if (M_Transaction || (bM_Repair && Kind != Begin))
		{
			return false;
		}
		M_Transaction = Revision;
		bM_Baseline = Kind == Begin;
		return Start(Body);
	}
	if (Revision != M_Transaction)
	{
		return false;
	}
	if (Kind == Rows)
	{
		return Append(Body);
	}
	FOwnerPacket Packet;
	if (not Finish(Body, Packet))
	{
		return false;
	}
	M_Transaction = 0;
	Reply = MoveTemp(Packet);
	return true;
}

bool FRTSOwnerMirror::Start(FRTSStartWire& Body)
{
	using namespace RTSOwnerWire;
	const uint8 Owner = uint8(Body.Read(1));
	const uint32 Base = Body.Number();
	M_Stamp = Body.Read(8);
	M_Count = Body.Number();
	M_Size = int32(Body.Number());
	const int32 Parts = int32(Body.Read(2));
	constexpr int32 MinRow = 18;
	constexpr int32 MaxRow = 79;
	if (not Body.Complete() || Owner != FRTSMatchSlots::Guest || M_Stamp < M_Current.Stamp
		|| not M_Count || M_Count > MaxChanges || M_Size < int32(M_Count) * MinRow
		|| M_Size > int32(M_Count) * MaxRow || Parts != FMath::DivideAndRoundUp(M_Size, Chunk)
		|| (bM_Baseline && (Base || M_Count > MaxRows)))
	{
		return false;
	}
	bM_Gap = not bM_Baseline && (not Base || Base != M_Current.Revision || M_Transaction != Base + 1);
	M_Index = 0;
	M_Parts = FRTSStartWire();
	return true;
}

bool FRTSOwnerMirror::Append(FRTSStartWire& Body)
{
	const int32 Index = int32(Body.Read(2));
	const int32 Parts = int32(Body.Read(2));
	const int32 Size = FMath::Min(RTSOwnerWire::Chunk, M_Size - M_Parts.Data.Num());
	if (not Body.bValid || Index != M_Index || Index >= Parts || Size <= 0
		|| Parts != FMath::DivideAndRoundUp(M_Size, RTSOwnerWire::Chunk) || Body.Data.Num() - Body.Cursor != Size)
	{
		return false;
	}
	M_Parts.Data.Append(Body.Data.GetData() + Body.Cursor, Size);
	Body.Cursor += Size;
	++M_Index;
	return true;
}

bool FRTSOwnerMirror::Decode(FOwnerFrame& Candidate)
{
	M_Changes.Reset();
	FOwnerKey Previous;
	for (uint32 Index = 0; Index < M_Count; ++Index)
	{
		FOwnerKey Key;
		TOptional<FOwnerValue> Value;
		if (not RTSOwnerWire::ReadChange(M_Parts, Key, Value) || (Index && not (Previous < Key)))
		{
			return false;
		}
		Previous = Key;
		if (not bM_Baseline)
		{
			M_Changes.Add(Key);
		}
		if (Value.IsSet())
		{
			Candidate.Values.Add(Key, Value.GetValue());
		}
		else if (bM_Baseline || not Candidate.Values.Remove(Key))
		{
			return false;
		}
	}
	return M_Parts.Complete() && Candidate.Values.Num() <= RTSOwnerWire::MaxRows && not Candidate.Values.IsEmpty();
}

bool FRTSOwnerMirror::Finish(FRTSStartWire& Body, FOwnerPacket& Reply)
{
	const FString Hash = Body.Text();
	constexpr int32 HexLength = 64;
	if (not Body.Complete() || Hash.Len() != HexLength || M_Parts.Data.Num() != M_Size)
	{
		return false;
	}
	FOwnerFrame Candidate;
	if (not bM_Baseline)
	{
		Candidate.Values = M_Current.Values;
	}
	Candidate.Revision = M_Transaction;
	Candidate.Stamp = M_Stamp;
	if (bM_Gap || not Decode(Candidate) || not Hash.Equals(Candidate.Digest(), ESearchCase::CaseSensitive))
	{
		if (bM_Baseline)
		{
			return false;
		}
		bM_Repair = true;
		Reply.Kind = RTSOwnerWire::Need;
		Reply.Body.Put(M_Current.Revision);
		return true;
	}
	M_Current = MoveTemp(Candidate);
	bM_Repair = false;
	Reply.Kind = RTSOwnerWire::Applied;
	Reply.Body.Put(M_Current.Revision);
	Reply.Body.PutText(Hash);
	return true;
}
