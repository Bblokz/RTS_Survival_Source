#include "RTSSnapshotWriter.h"

bool FRTSSnapshotWriter::Add(const ERTSSnapshotSection Target, const uint8 Kind, const uint64 Key,
	const TArray<uint8>& Row)
{
	using namespace RTSResumeWire;
	const uint8 Index = uint8(Target);
	if (Row.Num() > MaxRow || Row.Num() > MaxBytes - Bytes - RowHeader)
	{
		Error = TEXT("SnapshotOversize");
		return false;
	}
	if (bSealed || Index >= RTSResumeWire::Sections || Index < Building || not Kind || Row.IsEmpty()
		|| (Index == Building && (Kind < LastKind || (Kind == LastKind && Key <= LastKey))))
	{
		Error = TEXT("SnapshotOrder");
		return false;
	}
	auto& Block = Blocks[Index];
	Block.Put(Kind, 1);
	Block.Put(Key, 8);
	Block.Put(Row.Num(), 2);
	Block.Data.Append(Row);
	++Manifest.Sections[Index].Rows;
	Bytes += RowHeader + Row.Num();
	LastKind = Kind;
	LastKey = Key;
	Building = Index;
	return true;
}

bool FRTSSnapshotWriter::Seal()
{
	if (bSealed || not Error.IsEmpty())
	{
		return false;
	}
	for (int32 Index = 0; Index < RTSResumeWire::Sections; ++Index)
	{
		auto& Summary = Manifest.Sections[Index];
		Summary.Bytes = Blocks[Index].Data.Num();
		Summary.Digest = Blocks[Index].Digest();
	}
	FRTSSnapshotManifest Check;
	auto Encoded = Manifest.Encode();
	bSealed = Check.Decode(Encoded);
	return bSealed;
}

bool FRTSSnapshotWriter::Pump(TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send)
{
	using namespace RTSResumeWire;
	if (not bSealed || bEnded)
	{
		return false;
	}
	if (not bStarted)
	{
		bStarted = Send(Begin, Manifest.Encode());
		return bStarted;
	}
	if (Section == Sections)
	{
		bEnded = Send(End, Manifest.Proof());
		return bEnded;
	}
	if (Next >= Current().Parts() || Next - Acked >= Window)
	{
		return false;
	}
	auto Body = Prefix();
	Body.Put(Next);
	Body.Put(Current().Parts());
	const int32 Offset = int32(Next) * Chunk;
	const auto& Data = Blocks[Section].Data;
	Body.Data.Append(Data.GetData() + Offset, FMath::Min(Chunk, Data.Num() - Offset));
	if (not Send(Part, Body))
	{
		return false;
	}
	++Next;
	return true;
}

bool FRTSSnapshotWriter::Receive(const ERTSControl Kind, FRTSStartWire& Body)
{
	using namespace RTSResumeWire;
	if (not bStarted || bComplete)
	{
		return false;
	}
	if (bEnded)
	{
		const auto Proof = Manifest.Proof();
		bComplete = Kind == Complete && Body.bValid && Body.Data.Num() - Body.Cursor == Proof.Data.Num()
			&& FMemory::Memcmp(Proof.Data.GetData(), Body.Data.GetData() + Body.Cursor, Proof.Data.Num()) == 0;
		return bComplete;
	}
	if (Section >= Sections || not AcceptPrefix(Body))
	{
		return false;
	}
	if (Kind == Replace && not Pass && Body.Complete() && (Next || not Current().Bytes))
	{
		++Pass;
		Next = Acked = 0;
		return true;
	}
	const uint32 Count = Body.Number();
	if (Kind == Receipt && Body.Complete() && Count > Acked && Count <= Next)
	{
		Acked = Count;
		return true;
	}
	if (Kind != Applied || Next != Current().Parts() || Count != Current().Rows
		|| not Body.Text().Equals(Current().Digest, ESearchCase::CaseSensitive) || not Body.Complete())
	{
		return false;
	}
	Advance();
	Acked = 0;
	return true;
}
