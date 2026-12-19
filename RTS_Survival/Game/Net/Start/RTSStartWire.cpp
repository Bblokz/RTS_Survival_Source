#include "RTSStartWire.h"
THIRD_PARTY_INCLUDES_START
#include <openssl/sha.h>
THIRD_PARTY_INCLUDES_END

bool FRTSControlPacket::NetSerialize(FArchive& Archive, UPackageMap*, bool& bSuccess)
{
	uint16 Size = uint16(Bytes.Num());
	Archive << Size;
	bSuccess = not Archive.IsError() && Size >= Header && Size <= Header + MaxPayload;
	if (not bSuccess)
	{
		Archive.SetError();
		return true;
	}
	if (Archive.IsLoading())
	{
		Bytes.SetNumZeroed(Size);
	}
	Archive.Serialize(Bytes.GetData(), Size);
	bSuccess = not Archive.IsError();
	return true;
}

void FRTSStartWire::Put(uint64 Value, const int32 Width)
{
#if PLATFORM_LITTLE_ENDIAN
	if (Width > 0 && Width <= int32(sizeof(Value)))
	{
		const int32 Offset = Data.AddUninitialized(Width);
		FMemory::Memcpy(Data.GetData() + Offset, &Value, Width);
		return;
	}
#endif
	for (int32 Index = 0; Index < Width; ++Index)
	{
		Data.Add(uint8(Value));
		Value >>= 8;
	}
}

void FRTSStartWire::PutText(const FString& Value)
{
	const FTCHARToUTF8 Bytes(*Value);
	if (Bytes.Length() > MAX_uint16)
	{
		bValid = false;
		return;
	}
	Put(Bytes.Length(), 2);
	Data.Append(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
}

uint64 FRTSStartWire::Read(const int32 Width)
{
	if (Width < 1 || Width > 8 || Width > Data.Num() - Cursor)
	{
		bValid = false;
		return 0;
	}
	uint64 Value = 0;
	for (int32 Index = 0; Index < Width; ++Index)
	{
		Value |= uint64(Data[Cursor++]) << (8 * Index);
	}
	return Value;
}

FString FRTSStartWire::Text()
{
	const int32 Length = int32(Read(2));
	if (Length > Data.Num() - Cursor)
	{
		bValid = false;
		return {};
	}
	if (Length == 0)
	{
		return {};
	}
	const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Data.GetData() + Cursor), Length);
	const FString Result(Converted.Length(), Converted.Get());
	const FTCHARToUTF8 Canonical(*Result);
	bValid &= Canonical.Length() == Length && FMemory::Memcmp(Canonical.Get(), Data.GetData() + Cursor, Length) == 0;
	Cursor += Length;
	return Result;
}

FRTSControlPacket FRTSStartWire::Pack(const FRTSControlHeader& Header) const
{
	FRTSControlPacket Packet;
	if (not bValid || Data.Num() > FRTSControlPacket::MaxPayload)
	{
		return Packet;
	}
	FRTSStartWire Writer;
	Writer.Put(uint8(Header.Kind), 1);
	Writer.Put(1, 1);
	Writer.Put(Header.Nonce.A);
	Writer.Put(Header.Nonce.B);
	Writer.Put(Header.Nonce.C);
	Writer.Put(Header.Nonce.D);
	Writer.Put(Header.Generation);
	Writer.Put(Header.Round);
	Writer.Put(Data.Num(), 2);
	Writer.Put(Header.Sequence);
	Packet.Bytes = MoveTemp(Writer.Data);
	Packet.Bytes.Append(Data);
	return Packet;
}

bool FRTSStartWire::Open(const FRTSControlPacket& Packet, FRTSControlHeader& Header)
{
	Data = Packet.Bytes;
	Cursor = 0;
	bValid = true;
	Header.Kind = ERTSControl(Read(1));
	const uint8 Schema = uint8(Read(1));
	Header.Nonce.A = Number();
	Header.Nonce.B = Number();
	Header.Nonce.C = Number();
	Header.Nonce.D = Number();
	Header.Generation = Number();
	Header.Round = Number();
	const int32 Size = int32(Read(2));
	Header.Sequence = Number();
	return bValid && Schema == 1 && Header.Nonce.IsValid() && Header.Sequence && Header.Generation && Header.Round
		&& Size <= FRTSControlPacket::MaxPayload && Data.Num() - Cursor == Size;
}

void FRTSStartWire::WriteReport(const FRTSReadyReport& Report)
{
	Put(Report.Protocol);
	Put(Report.Format);
	PutText(Report.Map);
	PutText(Report.PackageHash);
	PutText(Report.SetupHash);
	Put(Report.MapCount);
	Put(Report.Checksum);
	Put(Report.Classes);
	PutText(Report.ManifestHash);
	Put(Report.Loaded);
	PutText(Report.FailedKey);
	Put(Report.Events);
	Put(Report.Epoch);
	Put(Report.Samples);
	Put(Report.Rtt);
	Put(Report.Uncertainty);
	Put(Report.Mask);
}

bool FRTSStartWire::ReadReport(FRTSReadyReport& Report)
{
	Report.Protocol = Number();
	Report.Format = Number();
	Report.Map = Text();
	Report.PackageHash = Text();
	Report.SetupHash = Text();
	Report.MapCount = Number();
	Report.Checksum = Number();
	Report.Classes = Number();
	Report.ManifestHash = Text();
	Report.Loaded = Number();
	Report.FailedKey = Text();
	Report.Events = Number();
	Report.Epoch = Number();
	Report.Samples = Number();
	Report.Rtt = Number();
	Report.Uncertainty = Number();
	Report.Mask = Number();
	return Complete();
}

void FRTSStartWire::WriteProposal(const FRTSStartProposal& Proposal)
{
	Put(Proposal.Attempt);
	Put(Proposal.Instant, 8);
	Put(Proposal.BaseTick);
	Put(Proposal.Epoch);
	PutText(Proposal.Digest);
}

bool FRTSStartWire::ReadProposal(FRTSStartProposal& Proposal)
{
	Proposal.Attempt = Number();
	Proposal.Instant = int64(Read(8));
	Proposal.BaseTick = Number();
	Proposal.Epoch = Number();
	Proposal.Digest = Text();
	return Complete() && Proposal.Instant > 0;
}

FString FRTSStartWire::Digest() const
{
	return Hash(Data);
}

FString FRTSStartWire::Hash(const TArray<uint8>& Bytes)
{
	uint8 Output[SHA256_DIGEST_LENGTH];
	SHA256(Bytes.GetData(), Bytes.Num(), Output);
	return BytesToHex(Output, SHA256_DIGEST_LENGTH);
}
