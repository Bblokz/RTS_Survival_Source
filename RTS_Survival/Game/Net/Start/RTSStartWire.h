#pragma once

#include "RTSMatchLink.h"
#include "RTSStartBarrier.h"

struct FRTSControlHeader
{
	ERTSControl Kind = ERTSControl::Prepare;
	FGuid Nonce;
	uint32 Generation = 1, Round = 1, Sequence = 0;
};

/** @brief Both peers hash the same little-endian bytes that the link transmits. */
struct FRTSStartWire
{
	TArray<uint8> Data;
	int32 Cursor = 0;
	bool bValid = true;

	void Put(uint64 Value, int32 Width = 4);
	void PutText(const FString& Value);
	uint64 Read(int32 Width = 4);
	uint32 Number() { return uint32(Read()); }
	FString Text();
	bool Complete() const { return bValid && Cursor == Data.Num(); }
	FRTSControlPacket Pack(const FRTSControlHeader& Header) const;
	bool Open(const FRTSControlPacket& Packet, FRTSControlHeader& Header);
	void WriteReport(const FRTSReadyReport& Report);
	bool ReadReport(FRTSReadyReport& Report);
	void WriteProposal(const FRTSStartProposal& Proposal);
	bool ReadProposal(FRTSStartProposal& Proposal);
	FString Digest() const;
	static FString Hash(const TArray<uint8>& Bytes);
};
