#include "RTSSnapshotReader.h"

bool FRTSSnapshotReader::Begin(FRTSStartWire& Body, const FRTSSnapshotManifest& Expected, const int64 Now)
{
	FRTSSnapshotManifest Incoming;
	if (bStarted || not Incoming.Decode(Body) || Incoming.Round != Expected.Round || Incoming.Epoch != Expected.Epoch
		|| Incoming.Id != Expected.Id || not Incoming.Setup.Equals(Expected.Setup, ESearchCase::CaseSensitive)
		|| Incoming.Cut.Tick != Expected.Cut.Tick || Incoming.Cut.Movement != Expected.Cut.Movement
		|| Incoming.Cut.Simulation != Expected.Cut.Simulation || Incoming.Cut.LastRequest != Expected.Cut.LastRequest)
	{
		return false;
	}
	Manifest = MoveTemp(Incoming);
	bStarted = true;
	ResetBlock(Now);
	return true;
}

void FRTSSnapshotReader::ResetBlock(const int64 Now)
{
	Block = FRTSStartWire();
	Rows = Reported = Next = LastKind = 0;
	LastKey = 0;
	LastProgress = Now;
	bApplying = bReadingBack = bRepair = false;
	if (Section < RTSResumeWire::Sections)
	{
		Block.Data.Reserve(Current().Bytes);
	}
}

bool FRTSSnapshotReader::Part(FRTSStartWire& Body, const int64 Now)
{
	using namespace RTSResumeWire;
	if (not bStarted || Section >= Sections || Body.Number() != Manifest.Id || Body.Read(1) != Section)
	{
		return false;
	}
	const uint8 IncomingPass = uint8(Body.Read(1));
	const uint32 Index = Body.Number();
	const uint32 Count = Body.Number();
	if (not Body.bValid || IncomingPass > Pass || Count != Current().Parts() || Index >= Count
		|| Body.Data.Num() - Body.Cursor != FMath::Min(Chunk, int32(Current().Bytes) - int32(Index) * Chunk))
	{
		return false;
	}
	if (IncomingPass < Pass || bRepair)
	{
		return true;
	}
	if (Index != Next)
	{
		bRepair = Index > Next;
		return bRepair;
	}
	Block.Data.Append(Body.Data.GetData() + Body.Cursor, Body.Data.Num() - Body.Cursor);
	++Next;
	LastProgress = Now;
	return true;
}

bool FRTSSnapshotReader::End(FRTSStartWire& Body)
{
	const auto Proof = Manifest.Proof();
	if (bEnded || Section != RTSResumeWire::Sections || not Body.bValid || Body.Data.Num() - Body.Cursor != Proof.Data.Num()
		|| FMemory::Memcmp(Body.Data.GetData() + Body.Cursor, Proof.Data.GetData(), Proof.Data.Num()))
	{
		return false;
	}
	bEnded = true;
	return true;
}

bool FRTSSnapshotReader::Row(IRTSReplicaSection& Replica)
{
	FRTSResumeRow Record;
	Record.Kind = uint8(Block.Read(1));
	Record.Key = Block.Read(8);
	const int32 Size = int32(Block.Read(2));
	if (not Block.bValid || not Record.Kind || Size <= 0 || Size > Block.Data.Num() - Block.Cursor
		|| Record.Kind < LastKind || (Record.Kind == LastKind && Record.Key <= LastKey))
	{
		return false;
	}
	LastKind = Record.Kind;
	LastKey = Record.Key;
	const int32 Offset = Block.Cursor;
	Block.Cursor += Size;
	++Rows;
	if (not bReadingBack)
	{
		Record.Data.Append(Block.Data.GetData() + Offset, Size);
		return Replica.Apply(Record);
	}
	if (not Replica.Observe(Record.Kind, Record.Key, Record.Data) || Record.Data.Num() != Size)
	{
		return false;
	}
#if RTS_WITH_MAP_TESTS
	if (FMemory::Memcmp(Block.Data.GetData() + Offset, Record.Data.GetData(), Size) != 0)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE mismatch section=%u row=%u kind=%u key=%llu"),
			uint32(Section), Rows, uint32(Record.Kind), Record.Key);
	}
#endif
	// Rebuild the entire row from observed state in place to stay within one staging allocation.
	FRTSStartWire Actual;
	Actual.Put(Record.Kind, 1);
	Actual.Put(Record.Key, 8);
	Actual.Put(Size, 2);
	Actual.Data.Append(Record.Data);
	FMemory::Memcpy(Block.Data.GetData() + Offset - RTSResumeWire::RowHeader, Actual.Data.GetData(), Actual.Data.Num());
	return true;
}

bool FRTSSnapshotReader::Process(IRTSReplicaSection& Replica)
{
	if (not bApplying)
	{
		if (not Block.Digest().Equals(Current().Digest, ESearchCase::CaseSensitive)
			|| not Replica.Start(ERTSSnapshotSection(Section), Pass != 0))
		{
			return false;
		}
		bApplying = true;
	}
	for (int32 Index = 0; Index < RTSResumeWire::Slice && Rows < Current().Rows; ++Index)
	{
		if (not Row(Replica))
		{
			return false;
		}
	}
	if (Rows < Current().Rows || bReadingBack)
	{
		return true;
	}
	if (not Block.Complete())
	{
		return false;
	}
	const auto Result = Replica.Resolve();
	if (Result == ERTSApplyResult::Applied)
	{
		bReadingBack = true;
		Block.Cursor = 0;
		LastKey = LastKind = Rows = 0;
	}
	return Result != ERTSApplyResult::Invalid;
}

bool FRTSSnapshotReader::Pump(IRTSReplicaSection& Replica, const int64 Now,
	TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send)
{
	using namespace RTSResumeWire;
	if (not bStarted || bComplete || bFailed)
	{
		return not bFailed;
	}
	if (Section == Sections)
	{
		bComplete = bEnded && Send(Complete, Manifest.Proof());
		return true;
	}
	constexpr int64 Stall = 10 * RTSStart::Second;
	bRepair |= Now - LastProgress >= Stall;
	if (bRepair)
	{
#if RTS_WITH_MAP_TESTS
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE snapshot section=%u pass=%u status=repair rows=%u expected=%u kind=%u key=%llu readback=%d idle_us=%lld"),
			uint32(Section), uint32(Pass), Rows, Current().Rows, uint32(LastKind), LastKey, int32(bReadingBack), Now - LastProgress);
#endif
		bFailed = Pass != 0;
		if (not bFailed && Send(Replace, Prefix()))
		{
			++Pass;
			ResetBlock(Now);
		}
		return not bFailed;
	}
	if (Next < Current().Parts())
	{
		auto Body = Prefix();
		Body.Put(Next);
		if (Reported < Next && Send(Receipt, Body))
		{
			Reported = Next;
		}
		return true;
	}
	const uint32 Previous = Rows;
	if (not Process(Replica))
	{
		bRepair = true;
		return true;
	}
	if (Rows != Previous)
	{
		LastProgress = Now;
	}
	if (not bReadingBack || Rows != Current().Rows)
	{
		return true;
	}
	const FString Actual = Block.Digest();
	if (not Block.Complete() || not Actual.Equals(Current().Digest, ESearchCase::CaseSensitive))
	{
		bRepair = true;
		return true;
	}
	auto Body = Prefix();
	Body.Put(Rows);
	Body.PutText(Actual);
	if (Send(Applied, Body))
	{
#if RTS_WITH_MAP_TESTS
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE snapshot section=%u pass=%u status=applied rows=%u"),
			uint32(Section), uint32(Pass), Rows);
#endif
		Advance();
		ResetBlock(Now);
	}
	return true;
}
