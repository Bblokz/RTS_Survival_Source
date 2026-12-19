// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSquadRoster.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"

#include "Containers/StringConv.h"

namespace RTSNetSquadRosterPrivate
{
	constexpr uint8 FlagHasIdentity = 0x01;
	constexpr uint8 FlagKeyIsMapName = 0x02;
	constexpr uint8 KnownFlags = FlagHasIdentity | FlagKeyIsMapName;

	void AppendNumber(TArray<uint8>& InOutBytes, const uint64 Value)
	{
		uint8 NumberBytes[FRTSNetUnitIdWire::MaxBytes];
		FRTSNetUnitId Number;
		Number.Value = Value;
		const int32 NumNumberBytes = FRTSNetUnitIdWire::Write(Number, NumberBytes);
		InOutBytes.Append(NumberBytes, NumNumberBytes);
	}

	/** @return False for a text that is longer than MaxTextBytes as UTF-8; nothing is written then. */
	bool TryAppendText(TArray<uint8>& InOutBytes, const FString& Text, const int32 MaxTextBytes)
	{
		const FTCHARToUTF8 Utf8(*Text);
		if (Utf8.Length() > MaxTextBytes)
		{
			return false;
		}
		AppendNumber(InOutBytes, static_cast<uint64>(Utf8.Length()));
		InOutBytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		return true;
	}

	/** Reads values off bytes that came from the network; never looks past the end. */
	struct FByteReader
	{
		const uint8* Bytes = nullptr;
		int32 NumBytes = 0;
		int32 Offset = 0;

		bool GetIsAtEnd() const { return Offset >= NumBytes; }

		bool TryReadByte(uint8& OutByte)
		{
			if (Bytes == nullptr || Offset >= NumBytes)
			{
				return false;
			}
			OutByte = Bytes[Offset++];
			return true;
		}

		bool TryReadNumber(const uint64 LargestValue, uint64& OutValue)
		{
			FRTSNetUnitId Number;
			int32 NumBytesRead = 0;
			if (Bytes == nullptr || Offset > NumBytes
				|| not FRTSNetUnitIdWire::TryRead(Bytes + Offset, NumBytes - Offset, Number, NumBytesRead))
			{
				return false;
			}
			Offset += NumBytesRead;
			OutValue = Number.Value;
			return Number.Value <= LargestValue;
		}

		bool TryReadText(const int32 MaxTextBytes, FString& OutText)
		{
			uint64 NumTextBytes = 0;
			if (not TryReadNumber(static_cast<uint64>(MaxTextBytes), NumTextBytes))
			{
				return false;
			}
			const int32 Length = static_cast<int32>(NumTextBytes);
			if (Length > NumBytes - Offset)
			{
				return false;
			}
			OutText = FString::ConstructFromPtrSize(reinterpret_cast<const UTF8CHAR*>(Bytes + Offset), Length);
			Offset += Length;
			return true;
		}
	};

	bool TryReadIdentity(FByteReader& Reader, const bool bKeyIsMapName, FRTSNetRosterSquadState& OutSquad)
	{
		OutSquad.bHasIdentity = true;
		OutSquad.Key.bIsMapName = bKeyIsMapName;
		if (not Reader.TryReadByte(OutSquad.OwningPlayer) || not FRTSMatchSlots::ValidWireOwner(OutSquad.OwningPlayer))
		{
			return false;
		}
		if (bKeyIsMapName)
		{
			return Reader.TryReadText(FRTSNetRosterWire::MaxMapNameBytes, OutSquad.Key.MapName);
		}
		return Reader.TryReadNumber(MAX_uint64, OutSquad.Key.NetId);
	}

	bool TryReadSquad(FByteReader& Reader, FRTSNetRosterSquadState& OutSquad)
	{
		uint64 SquadId = 0;
		uint8 Flags = 0;
		if (not Reader.TryReadNumber(FRTSNetSquadSlotId::LargestSquadId, SquadId) || SquadId < FRTSNetSquadSlotId::FirstSquadId
			|| not Reader.TryReadByte(Flags) || (Flags & ~KnownFlags) != 0)
		{
			return false;
		}
		OutSquad.SquadId = static_cast<uint32>(SquadId);
		const bool bHasIdentity = (Flags & FlagHasIdentity) != 0;
		if (bHasIdentity && not TryReadIdentity(Reader, (Flags & FlagKeyIsMapName) != 0, OutSquad))
		{
			return false;
		}
		uint64 LiveMask = 0;
		if (not Reader.TryReadNumber(MAX_uint32, LiveMask))
		{
			return false;
		}
		OutSquad.LiveMask = static_cast<uint32>(LiveMask);
		uint64 HiddenMask = 0;
		// Only a soldier that is there can be hidden.
		if (not Reader.TryReadNumber(MAX_uint32, HiddenMask) || (HiddenMask & ~LiveMask) != 0)
		{
			return false;
		}
		OutSquad.HiddenMask = static_cast<uint32>(HiddenMask);
		for (int32 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
		{
			if ((OutSquad.LiveMask & (1u << Slot)) == 0)
			{
				continue;
			}
			uint64 ClassIndex = 0;
			if (not Reader.TryReadNumber(FRTSNetRosterWire::MaxClassIndex, ClassIndex))
			{
				return false;
			}
			OutSquad.ClassOfSlot[Slot] = static_cast<uint16>(ClassIndex);
		}
		return true;
	}

	bool TryReadRecord(FByteReader& Reader, FRTSNetRosterRecord& OutRecord)
	{
		uint8 Kind = 0;
		if (not Reader.TryReadByte(Kind))
		{
			return false;
		}
		uint64 Number = 0;
		switch (Kind)
		{
		case static_cast<uint8>(ERTSNetRosterRecordKind::ClassDefined):
			OutRecord.Kind = ERTSNetRosterRecordKind::ClassDefined;
			if (not Reader.TryReadNumber(FRTSNetRosterWire::MaxClassIndex, Number))
			{
				return false;
			}
			OutRecord.ClassIndex = static_cast<uint32>(Number);
			return Reader.TryReadText(FRTSNetRosterWire::MaxClassPathBytes, OutRecord.ClassPath);
		case static_cast<uint8>(ERTSNetRosterRecordKind::Squad):
			OutRecord.Kind = ERTSNetRosterRecordKind::Squad;
			return TryReadSquad(Reader, OutRecord.Squad);
		case static_cast<uint8>(ERTSNetRosterRecordKind::SquadRemoved):
			OutRecord.Kind = ERTSNetRosterRecordKind::SquadRemoved;
			if (not Reader.TryReadNumber(FRTSNetSquadSlotId::LargestSquadId, Number) || Number < FRTSNetSquadSlotId::FirstSquadId)
			{
				return false;
			}
			OutRecord.Squad.SquadId = static_cast<uint32>(Number);
			return true;
		case static_cast<uint8>(ERTSNetRosterRecordKind::MapSquadRemoved):
			OutRecord.Kind = ERTSNetRosterRecordKind::MapSquadRemoved;
			return Reader.TryReadText(FRTSNetRosterWire::MaxMapNameBytes, OutRecord.MapName) && not OutRecord.MapName.IsEmpty();
		case static_cast<uint8>(ERTSNetRosterRecordKind::Reset):
			OutRecord.Kind = ERTSNetRosterRecordKind::Reset;
			if (not Reader.TryReadNumber(MAX_uint32, Number))
			{
				return false;
			}
			OutRecord.Generation = static_cast<uint32>(Number);
			return true;
		default:
			// A kind this build does not know: its length is not known either.
			return false;
		}
	}

	/** @return Whether the message kept within MaxBytes; when not, it is cut back to NumBytesBefore. */
	bool KeepIfFits(TArray<uint8>& InOutMessage, const int32 NumBytesBefore, const int32 MaxBytes)
	{
		if (InOutMessage.Num() <= MaxBytes)
		{
			return true;
		}
		InOutMessage.SetNum(NumBytesBefore, EAllowShrinking::No);
		return false;
	}
}

bool FRTSNetRosterSlots::TryTake(const double NowSeconds, const uint32 BlockedMask, uint8& OutSlot)
{
	if (M_NumEverTaken < FRTSNetSquadSlotId::MaxSlots)
	{
		OutSlot = static_cast<uint8>(M_NumEverTaken++);
		M_LiveMask |= 1u << OutSlot;
		return true;
	}
	int32 LongestFree = INDEX_NONE;
	for (int32 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
	{
		const uint32 SlotBit = 1u << Slot;
		const bool bMayBeTaken = (M_LiveMask & SlotBit) == 0 && (BlockedMask & SlotBit) == 0
			&& NowSeconds - M_FreedAtSeconds[Slot] >= ReuseWaitSeconds;
		if (bMayBeTaken && (LongestFree == INDEX_NONE || M_FreedAtSeconds[Slot] < M_FreedAtSeconds[LongestFree]))
		{
			LongestFree = Slot;
		}
	}
	if (LongestFree == INDEX_NONE)
	{
		return false;
	}
	OutSlot = static_cast<uint8>(LongestFree);
	M_LiveMask |= 1u << OutSlot;
	return true;
}

bool FRTSNetRosterSlots::Free(const uint8 Slot, const double NowSeconds)
{
	if (not GetIsLive(Slot))
	{
		return false;
	}
	M_LiveMask &= ~(1u << Slot);
	M_FreedAtSeconds[Slot] = NowSeconds;
	return true;
}

FRTSNetRosterDiff FRTSNetRosterDiff::Make(const uint32 OldMask, const uint16* OldClassOfSlot, const uint32 NewMask,
                                          const uint16* NewClassOfSlot)
{
	FRTSNetRosterDiff Diff;
	Diff.AddedMask = NewMask & ~OldMask;
	Diff.RemovedMask = OldMask & ~NewMask;
	if (OldClassOfSlot == nullptr || NewClassOfSlot == nullptr)
	{
		return Diff;
	}
	const uint32 KeptMask = OldMask & NewMask;
	for (int32 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
	{
		const uint32 SlotBit = 1u << Slot;
		// Another class in a slot that stayed taken: another soldier stands there.
		if ((KeptMask & SlotBit) != 0 && OldClassOfSlot[Slot] != NewClassOfSlot[Slot])
		{
			Diff.AddedMask |= SlotBit;
			Diff.RemovedMask |= SlotBit;
		}
	}
	return Diff;
}

void FRTSNetRosterWire::Begin(TArray<uint8>& OutMessage)
{
	OutMessage.Reset();
	OutMessage.Add(FormatVersion);
}

bool FRTSNetRosterWire::TryAppendClass(TArray<uint8>& InOutMessage, const uint32 ClassIndex, const FString& ClassPath,
                                       const int32 MaxBytes)
{
	using namespace RTSNetSquadRosterPrivate;
	if (ClassIndex > MaxClassIndex)
	{
		return false;
	}
	const int32 NumBytesBefore = InOutMessage.Num();
	InOutMessage.Add(static_cast<uint8>(ERTSNetRosterRecordKind::ClassDefined));
	AppendNumber(InOutMessage, ClassIndex);
	if (not TryAppendText(InOutMessage, ClassPath, MaxClassPathBytes))
	{
		InOutMessage.SetNum(NumBytesBefore, EAllowShrinking::No);
		return false;
	}
	return KeepIfFits(InOutMessage, NumBytesBefore, MaxBytes);
}

bool FRTSNetRosterWire::TryAppendSquad(TArray<uint8>& InOutMessage, const FRTSNetRosterSquadState& Squad,
                                       const int32 MaxBytes)
{
	using namespace RTSNetSquadRosterPrivate;
	if (Squad.SquadId < FRTSNetSquadSlotId::FirstSquadId || Squad.SquadId > FRTSNetSquadSlotId::LargestSquadId)
	{
		return false;
	}
	const int32 NumBytesBefore = InOutMessage.Num();
	InOutMessage.Add(static_cast<uint8>(ERTSNetRosterRecordKind::Squad));
	AppendNumber(InOutMessage, Squad.SquadId);
	const bool bKeyIsMapName = Squad.bHasIdentity && Squad.Key.bIsMapName;
	InOutMessage.Add(static_cast<uint8>((Squad.bHasIdentity ? FlagHasIdentity : 0) | (bKeyIsMapName ? FlagKeyIsMapName : 0)));
	if (Squad.bHasIdentity)
	{
		InOutMessage.Add(Squad.OwningPlayer);
	}
	if (bKeyIsMapName && not TryAppendText(InOutMessage, Squad.Key.MapName, MaxMapNameBytes))
	{
		InOutMessage.SetNum(NumBytesBefore, EAllowShrinking::No);
		return false;
	}
	if (Squad.bHasIdentity && not bKeyIsMapName)
	{
		AppendNumber(InOutMessage, Squad.Key.NetId);
	}
	AppendNumber(InOutMessage, Squad.LiveMask);
	AppendNumber(InOutMessage, Squad.HiddenMask & Squad.LiveMask);
	for (int32 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
	{
		if ((Squad.LiveMask & (1u << Slot)) != 0)
		{
			AppendNumber(InOutMessage, Squad.ClassOfSlot[Slot]);
		}
	}
	return KeepIfFits(InOutMessage, NumBytesBefore, MaxBytes);
}

bool FRTSNetRosterWire::TryAppendSquadRemoved(TArray<uint8>& InOutMessage, const uint32 SquadId, const int32 MaxBytes)
{
	using namespace RTSNetSquadRosterPrivate;
	if (SquadId < FRTSNetSquadSlotId::FirstSquadId || SquadId > FRTSNetSquadSlotId::LargestSquadId)
	{
		return false;
	}
	const int32 NumBytesBefore = InOutMessage.Num();
	InOutMessage.Add(static_cast<uint8>(ERTSNetRosterRecordKind::SquadRemoved));
	AppendNumber(InOutMessage, SquadId);
	return KeepIfFits(InOutMessage, NumBytesBefore, MaxBytes);
}

bool FRTSNetRosterWire::TryAppendMapSquadRemoved(TArray<uint8>& InOutMessage, const FString& MapName, const int32 MaxBytes)
{
	using namespace RTSNetSquadRosterPrivate;
	const int32 NumBytesBefore = InOutMessage.Num();
	InOutMessage.Add(static_cast<uint8>(ERTSNetRosterRecordKind::MapSquadRemoved));
	if (MapName.IsEmpty() || not TryAppendText(InOutMessage, MapName, MaxMapNameBytes))
	{
		InOutMessage.SetNum(NumBytesBefore, EAllowShrinking::No);
		return false;
	}
	return KeepIfFits(InOutMessage, NumBytesBefore, MaxBytes);
}

bool FRTSNetRosterWire::TryAppendReset(TArray<uint8>& InOutMessage, const uint32 Generation, const int32 MaxBytes)
{
	using namespace RTSNetSquadRosterPrivate;
	const int32 NumBytesBefore = InOutMessage.Num();
	InOutMessage.Add(static_cast<uint8>(ERTSNetRosterRecordKind::Reset));
	AppendNumber(InOutMessage, Generation);
	return KeepIfFits(InOutMessage, NumBytesBefore, MaxBytes);
}

bool FRTSNetRosterWire::TryRead(const uint8* Bytes, const int32 NumBytes, TArray<FRTSNetRosterRecord>& OutRecords)
{
	using namespace RTSNetSquadRosterPrivate;
	OutRecords.Reset();
	FByteReader Reader;
	Reader.Bytes = Bytes;
	Reader.NumBytes = NumBytes;
	uint8 Version = 0;
	if (NumBytes > MaxMessageBytes || not Reader.TryReadByte(Version) || Version != FormatVersion)
	{
		return false;
	}
	while (not Reader.GetIsAtEnd())
	{
		FRTSNetRosterRecord& Record = OutRecords.AddDefaulted_GetRef();
		if (not TryReadRecord(Reader, Record))
		{
			OutRecords.Reset();
			return false;
		}
	}
	return true;
}
