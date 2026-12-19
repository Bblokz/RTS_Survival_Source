#pragma once

#include "RTS_Survival/Game/Net/State/RTSNetLinePieces.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"

/** @brief Keep the complete layout in memory and use the original 16-byte pieces inside bounded W records. */
struct FRTSOrderLines
{
	static constexpr int32 Limit = 512;
	static constexpr uint8 Extended = MAX_uint8;
	static bool NeedsParts(const TArray<FRTSNetLinePiece>& Pieces);
	static bool IsExtended(const TArray<uint8>& Bytes);
	static void Store(const TArray<FRTSNetLinePiece>& Pieces, uint8 Header, TArray<uint8>& Bytes);
	static bool Load(const uint8* Data, int32 Length, TArray<FRTSNetLinePiece>& Pieces, uint8& Header);
	static TArray<TArray<uint8>> Split(const FRTSNetRuntimeActorRecordData& Record, uint32 Revision);
	static bool Parse(const uint8* Data, int32 Length, FRTSNetRuntimeActorRecordData& Record);

	// W is ordered. The feed emits each revision contiguously, so only one assembly can exist.
	TMap<uint32, uint32> Applied;
	uint32 Id = 0;
	uint32 Version = 0;
	uint16 Total = 0;
	uint8 Header = 0;
	FRTSNetRuntimeActorRecordData Base;
	TArray<FRTSNetLinePiece> Staged;
	bool Accept(const FRTSNetRuntimeActorRecordData& Part, FRTSNetRuntimeActorRecordData& Complete);
};
