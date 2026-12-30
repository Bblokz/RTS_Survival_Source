// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"

#include <cstring>
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "Containers/StringConv.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"

namespace RTSNetWorldRecordsPrivate
{
	void AppendNumber(TArray<uint8>& InOutBytes, const uint64 Value)
	{
		uint8 NumberBytes[FRTSNetUnitIdWire::MaxBytes];
		FRTSNetUnitId Number;
		Number.Value = Value;
		const int32 NumNumberBytes = FRTSNetUnitIdWire::Write(Number, NumberBytes);
		InOutBytes.Append(NumberBytes, NumNumberBytes);
	}

	bool GetIsKnownKind(const uint8 KindByte)
	{
		return KindByte == static_cast<uint8>(ERTSNetWorldRecordKind::ClassInUse)
			|| KindByte == static_cast<uint8>(ERTSNetWorldRecordKind::MapActorRemoved)
			|| KindByte == static_cast<uint8>(ERTSNetWorldRecordKind::DeathExpected)
			|| KindByte == static_cast<uint8>(ERTSNetWorldRecordKind::ObjectState)
			|| KindByte == static_cast<uint8>(ERTSNetWorldRecordKind::PoolSlot)
			|| KindByte == static_cast<uint8>(ERTSNetWorldRecordKind::CoopSupplyBay)
			|| KindByte == static_cast<uint8>(ERTSNetWorldRecordKind::MissionState)
			|| KindByte == static_cast<uint8>(ERTSNetWorldRecordKind::RuntimeActor);
	}

	// What a class path a client loads ahead starts and ends with.
	const TCHAR* const GameContentRoot = TEXT("/Game/");
	const TCHAR* const BlueprintClassSuffix = TEXT("_C");
	// Between the level and the name in the key of a removed map actor; in neither of the two.
	const TCHAR* const KeySeparator = TEXT(":");

	void AppendText(TArray<uint8>& InOutBytes, const FTCHARToUTF8& Utf8)
	{
		AppendNumber(InOutBytes, static_cast<uint64>(Utf8.Length()));
		InOutBytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	}

	/**
	 * @brief Reads a length and that many bytes of UTF-8 at Offset. Never looks past NumBytes.
	 * @return False for a text longer than MaxTextBytes, an empty one where none may be, or bytes that end
	 * inside the text.
	 */
	bool TryReadText(const uint8* Bytes, const int32 NumBytes, int32& InOutOffset, const int32 MaxTextBytes,
	                 const bool bMayBeEmpty, FString& OutText)
	{
		FRTSNetUnitId LengthNumber;
		int32 NumLengthBytes = 0;
		if (not FRTSNetUnitIdWire::TryRead(Bytes + InOutOffset, NumBytes - InOutOffset, LengthNumber, NumLengthBytes))
		{
			return false;
		}
		InOutOffset += NumLengthBytes;
		const bool bIsEmptyWhereNoneMayBe = LengthNumber.Value == 0 && not bMayBeEmpty;
		if (bIsEmptyWhereNoneMayBe || LengthNumber.Value > static_cast<uint64>(MaxTextBytes))
		{
			return false;
		}
		const int32 Length = static_cast<int32>(LengthNumber.Value);
		if (Length > NumBytes - InOutOffset || std::memchr(Bytes + InOutOffset, 0, Length) != nullptr)
		{
			return false;
		}
		OutText = FString::ConstructFromPtrSize(reinterpret_cast<const UTF8CHAR*>(Bytes + InOutOffset), Length);
		InOutOffset += Length;
		return true;
	}

	/**
	 * @brief Reads a length and that many bytes at Offset. Never looks past NumBytes.
	 * @return False for an empty body, one over the limit or bytes that end inside it.
	 */
	bool TryReadBody(const uint8* Bytes, const int32 NumBytes, int32& InOutOffset, TArray<uint8>& OutBody)
	{
		FRTSNetUnitId LengthNumber;
		int32 NumLengthBytes = 0;
		if (not FRTSNetUnitIdWire::TryRead(Bytes + InOutOffset, NumBytes - InOutOffset, LengthNumber, NumLengthBytes))
		{
			return false;
		}
		InOutOffset += NumLengthBytes;
		if (LengthNumber.Value == 0 || LengthNumber.Value > static_cast<uint64>(FRTSNetWorldRecordWire::MaxBodyBytes))
		{
			return false;
		}
		const int32 Length = static_cast<int32>(LengthNumber.Value);
		if (Length > NumBytes - InOutOffset)
		{
			return false;
		}
		OutBody.Reset();
		OutBody.Append(Bytes + InOutOffset, Length);
		InOutOffset += Length;
		return true;
	}

	bool ReadPoolSlot(const uint8* Bytes, const int32 NumBytes, int32& Offset, FRTSNetPoolSlot& Slot)
	{
		auto Read = [&](const uint64 Limit, uint64& Value)
		{
			FRTSNetUnitId Number;
			int32 Count = 0;
			if (not FRTSNetUnitIdWire::TryRead(Bytes + Offset, NumBytes - Offset, Number, Count)
				|| Count != FRTSNetUnitIdWire::GetNumBytes(Number) || Number.Value > Limit)
			{
				return false;
			}
			Offset += Count;
			Value = Number.Value;
			return true;
		};
		uint64 Index = 0;
		uint64 Generation = 0;
		uint64 AmountCode = 0;
		uint64 TimeCode = 0;
		if (not Read(MAX_uint16, Index) || not Read(MAX_int32, Generation)
			|| not Read(uint64(MAX_int32) + 1, AmountCode) || not Read(uint64(MAX_uint32) * 2, TimeCode))
		{
			return false;
		}
		Slot.Index = static_cast<int32>(Index);
		Slot.Generation = static_cast<int32>(Generation);
		Slot.Amount = static_cast<int32>(int64(AmountCode) - 1);
		Slot.StartMs = int64(TimeCode >> 1) ^ -int64(TimeCode & 1);
		return Slot.Generation > 0 || Slot.StartMs == 0;
	}

	bool AppendPoolSlot(TArray<uint8>& Message, const FRTSNetWorldRecord& Record, const int32 MaxBytes)
	{
		const int32 Before = Message.Num();
		if (not FRTSNetWorldRecordWire::TryAppend(Message, ERTSNetWorldRecordKind::MapActorRemoved,
			Record.Text, MaxBytes, Record.LevelPackage))
		{
			return false;
		}
		Message[Before] = static_cast<uint8>(ERTSNetWorldRecordKind::PoolSlot);
		const FRTSNetPoolSlot& Slot = Record.Slot;
		AppendNumber(Message, Slot.Index);
		AppendNumber(Message, Slot.Generation);
		AppendNumber(Message, int64(Slot.Amount) + 1);
		const int64 TimeCode = Slot.StartMs < 0 ? -2 * Slot.StartMs - 1 : 2 * Slot.StartMs;
		AppendNumber(Message, static_cast<uint64>(TimeCode));
		if (Message.Num() <= MaxBytes)
		{
			return true;
		}
		Message.SetNum(Before, EAllowShrinking::No);
		return false;
	}

	bool ValidObject(const FRTSNetWorldRecord& Record)
	{
		const FRTSNetAddress Address{Record.Address >> 2, ERTSNetAddressKind(Record.Address & 3)};
		return Address.Id && Address.IsWellFormed() && (Record.Facet <= uint8(ERTSNetFacet::Training)
			|| PDMerge::Net::ValidMergeFacet(Record))
			&& (Record.Facet != uint8(ERTSNetFacet::Garrison) || (Address.Kind == ERTSNetAddressKind::Soldier
				&& Record.Body.Num() == sizeof(uint32) + sizeof(uint16)))
			&& Record.Body.Num() <= FRTSNetWorldRecordWire::MaxBodyBytes;
	}

	bool ReadObject(const uint8* Bytes, const int32 Size, int32& Offset, FRTSNetWorldRecord& Record)
	{
		FRTSNetUnitId Number;
		int32 Width = 0;
		if (not FRTSNetUnitIdWire::TryRead(Bytes + Offset, Size - Offset, Number, Width))
		{
			return false;
		}
		Offset += Width;
		Record.Address = Number.Value;
		if (Record.Kind == ERTSNetWorldRecordKind::DeathExpected)
		{
			return ValidObject(Record);
		}
		const bool bSoldier = (Record.Address & 3) == uint8(ERTSNetAddressKind::Soldier);
		constexpr int32 FacetAndVersion = 3;
		if (Size - Offset < FacetAndVersion + int32(bSoldier))
		{
			return false;
		}
		Record.Facet = Bytes[Offset++];
		Record.Version = Bytes[Offset] | (uint16(Bytes[Offset + 1]) << 8);
		Offset += sizeof(uint16);
		Record.Generation = bSoldier ? Bytes[Offset++] : 0;
		if (not FRTSNetUnitIdWire::TryRead(Bytes + Offset, Size - Offset, Number, Width))
		{
			return false;
		}
		Offset += Width;
		if (Number.Value > FRTSNetWorldRecordWire::MaxBodyBytes || Number.Value > uint64(Size - Offset))
		{
			return false;
		}
		Record.Body.Append(Bytes + Offset, int32(Number.Value));
		Offset += int32(Number.Value);
		return ValidObject(Record);
	}

	bool AppendObject(TArray<uint8>& Bytes, const FRTSNetWorldRecord& Record, const int32 MaxBytes)
	{
		const int32 Start = Bytes.Num();
		Bytes.Add(uint8(Record.Kind));
		AppendNumber(Bytes, Record.Address);
		if (Record.Kind == ERTSNetWorldRecordKind::DeathExpected)
		{
			if (Bytes.Num() <= MaxBytes)
			{
				return true;
			}
			Bytes.SetNum(Start, EAllowShrinking::No);
			return false;
		}
		Bytes.Add(Record.Facet);
		Bytes.Add(uint8(Record.Version));
		Bytes.Add(uint8(Record.Version >> 8));
		if ((Record.Address & 3) == uint8(ERTSNetAddressKind::Soldier))
		{
			Bytes.Add(Record.Generation);
		}
		AppendNumber(Bytes, Record.Body.Num());
		if (Bytes.Num() + Record.Body.Num() > MaxBytes)
		{
			Bytes.SetNum(Start, EAllowShrinking::No);
			return false;
		}
		Bytes.Append(Record.Body);
		return true;
	}

	/**
	 * @brief Reads one record at Offset. Never looks past NumBytes.
	 * @return False for an unknown kind, an empty or too long text, or bytes that end inside the record.
	 */
	bool TryReadRecord(const uint8* Bytes, const int32 NumBytes, int32& InOutOffset, FRTSNetWorldRecord& OutRecord)
	{
		const uint8 KindByte = Bytes[InOutOffset++];
		if (not GetIsKnownKind(KindByte))
		{
			return false;
		}
		OutRecord.Kind = static_cast<ERTSNetWorldRecordKind>(KindByte);
		if (OutRecord.Kind == ERTSNetWorldRecordKind::ObjectState || OutRecord.Kind == ERTSNetWorldRecordKind::DeathExpected)
		{
			return ReadObject(Bytes, NumBytes, InOutOffset, OutRecord);
		}
		if (OutRecord.Kind == ERTSNetWorldRecordKind::RuntimeActor || OutRecord.Kind == ERTSNetWorldRecordKind::MissionState
			|| OutRecord.Kind == ERTSNetWorldRecordKind::CoopSupplyBay)
		{
			return TryReadBody(Bytes, NumBytes, InOutOffset, OutRecord.Body);
		}
		// The level goes before the name; an empty one is the persistent level.
		const bool bPool = OutRecord.Kind == ERTSNetWorldRecordKind::PoolSlot;
		const bool bHasLevel = bPool || OutRecord.Kind == ERTSNetWorldRecordKind::MapActorRemoved;
		if (bHasLevel && not TryReadText(Bytes, NumBytes, InOutOffset, FRTSNetWorldRecordWire::MaxLevelNameBytes, true,
		                                 OutRecord.LevelPackage))
		{
			return false;
		}
		return TryReadText(Bytes, NumBytes, InOutOffset, FRTSNetWorldRecordWire::GetMaxTextBytes(
			bPool ? ERTSNetWorldRecordKind::MapActorRemoved : OutRecord.Kind), false, OutRecord.Text)
			&& (not bPool || ReadPoolSlot(Bytes, NumBytes, InOutOffset, OutRecord.Slot));
	}
}

void FRTSNetWorldRecordWire::Begin(TArray<uint8>& OutMessage)
{
	OutMessage.Reset();
	OutMessage.Add(FormatVersion);
}

int32 FRTSNetWorldRecordWire::GetMaxTextBytes(const ERTSNetWorldRecordKind Kind)
{
	switch (Kind)
	{
	case ERTSNetWorldRecordKind::ClassInUse: return MaxClassPathBytes;
	case ERTSNetWorldRecordKind::MapActorRemoved: return MaxActorNameBytes;
	default: return 0;
	}
}

bool FRTSNetWorldRecordWire::GetIsWritable(const ERTSNetWorldRecordKind Kind, const FString& Text)
{
	if (Text.IsEmpty())
	{
		return false;
	}
	const FTCHARToUTF8 Utf8(*Text);
	return Utf8.Length() > 0 && Utf8.Length() <= GetMaxTextBytes(Kind);
}

bool FRTSNetWorldRecordWire::GetIsLoadableClassPath(const FString& ClassPath)
{
	using namespace RTSNetWorldRecordsPrivate;
	return ClassPath.StartsWith(GameContentRoot, ESearchCase::CaseSensitive)
		&& ClassPath.EndsWith(BlueprintClassSuffix, ESearchCase::CaseSensitive);
}

bool FRTSNetWorldRecordWire::TryAppend(TArray<uint8>& InOutMessage, const ERTSNetWorldRecordKind Kind,
                                       const FString& Text, const int32 MaxBytes, const FString& LevelPackage)
{
	using namespace RTSNetWorldRecordsPrivate;
	const FTCHARToUTF8 Utf8(*Text);
	const FTCHARToUTF8 LevelUtf8(*LevelPackage);
	const bool bHasLevel = Kind == ERTSNetWorldRecordKind::MapActorRemoved;
	if (Utf8.Length() <= 0 || Utf8.Length() > GetMaxTextBytes(Kind) || (bHasLevel && LevelUtf8.Length() > MaxLevelNameBytes))
	{
		return false;
	}
	const int32 NumBytesBefore = InOutMessage.Num();
	InOutMessage.Add(static_cast<uint8>(Kind));
	if (bHasLevel)
	{
		AppendText(InOutMessage, LevelUtf8);
	}
	AppendText(InOutMessage, Utf8);
	if (InOutMessage.Num() > MaxBytes)
	{
		InOutMessage.SetNum(NumBytesBefore, EAllowShrinking::No);
		return false;
	}
	return true;
}

bool FRTSNetWorldRecordWire::TryAppendBody(TArray<uint8>& InOutMessage, const TArray<uint8>& Body, const int32 MaxBytes,
	const ERTSNetWorldRecordKind Kind)
{
	using namespace RTSNetWorldRecordsPrivate;
	if ((Kind != ERTSNetWorldRecordKind::RuntimeActor && Kind != ERTSNetWorldRecordKind::MissionState
		&& Kind != ERTSNetWorldRecordKind::CoopSupplyBay) || Body.Num() <= 0 || Body.Num() > MaxBodyBytes)
	{
		return false;
	}
	const int32 NumBytesBefore = InOutMessage.Num();
	InOutMessage.Add(static_cast<uint8>(Kind));
	AppendNumber(InOutMessage, static_cast<uint64>(Body.Num()));
	InOutMessage.Append(Body);
	if (InOutMessage.Num() > MaxBytes)
	{
		InOutMessage.SetNum(NumBytesBefore, EAllowShrinking::No);
		return false;
	}
	return true;
}

bool FRTSNetWorldRecordWire::TryRead(const uint8* Bytes, const int32 NumBytes, TArray<FRTSNetWorldRecord>& OutRecords)
{
	using namespace RTSNetWorldRecordsPrivate;
	OutRecords.Reset();
	if (Bytes == nullptr || NumBytes < 1 || Bytes[0] != FormatVersion)
	{
		return false;
	}
	int32 Offset = 1;
	while (Offset < NumBytes)
	{
		FRTSNetWorldRecord Record;
		if (not TryReadRecord(Bytes, NumBytes, Offset, Record))
		{
			OutRecords.Reset();
			return false;
		}
		OutRecords.Add(MoveTemp(Record));
	}
	return true;
}

bool FRTSNetWaitingMapActors::KeepIfLevelMissing(const FRTSNetMapActorKey& Key, const ERTSNetMapActorLookup Lookup)
{
	if (Lookup != ERTSNetMapActorLookup::LevelNotLoaded)
	{
		return false;
	}
	if (M_Keys.Contains(Key))
	{
		return true;
	}
	if (M_Keys.Num() >= MaxWaiting)
	{
		++M_NumDropped;
		return false;
	}
	M_Keys.Add(Key);
	return true;
}

bool FRTSNetHostWorldRecords::Add(const ERTSNetWorldRecordKind Kind, const FString& Text, const FString& LevelPackage,
                                  TSet<FString>& InOutKnown)
{
	const FString Key = LevelPackage.IsEmpty() ? Text : LevelPackage + RTSNetWorldRecordsPrivate::KeySeparator + Text;
	if (InOutKnown.Contains(Key))
	{
		return false;
	}
	// Known from here on, also when it cannot be sent: it is refused once, not with every use.
	InOutKnown.Add(Key);
	const bool bIsLevelWritable = FTCHARToUTF8(*LevelPackage).Length() <= FRTSNetWorldRecordWire::MaxLevelNameBytes;
	if (not bIsLevelWritable || not FRTSNetWorldRecordWire::GetIsWritable(Kind, Text))
	{
		++M_Stats.RecordsRefused;
		return false;
	}
	FRTSNetWorldRecord Record;
	Record.Kind = Kind;
	Record.Text = Text;
	Record.LevelPackage = LevelPackage;
	M_Records.Add(MoveTemp(Record));
	return true;
}

bool FRTSNetHostWorldRecords::AddClassInUse(const FString& ClassPath)
{
	return Add(ERTSNetWorldRecordKind::ClassInUse, ClassPath, FString(), M_ClassPaths);
}

bool FRTSNetHostWorldRecords::AddRemovedMapActor(const FString& ActorName, const FString& LevelPackage)
{
	return Add(ERTSNetWorldRecordKind::MapActorRemoved, ActorName, LevelPackage, M_RemovedMapActorNames);
}

void FRTSNetHostWorldRecords::ExpectDeath(const uint64 Address)
{
	auto& Record = M_Records.AddDefaulted_GetRef();
	Record.Kind = ERTSNetWorldRecordKind::DeathExpected;
	Record.Address = Address;
	M_PendingSoldierDeaths += (Address & 3) == uint8(ERTSNetAddressKind::Soldier) ? 1 : 0;
}

void FRTSNetHostWorldRecords::AddObjectState(FRTSNetWorldRecord Record)
{
	if (RTSNetWorldRecordsPrivate::ValidObject(Record))
	{
		Record.Kind = ERTSNetWorldRecordKind::ObjectState;
		if (PDMerge::Net::IsMergeFacet(Record.Facet))
		{
			// Merge never targets a soldier. Generation is local queue storage here, omitted by AppendObject.
			constexpr uint8 MovedOnce = 1;
			Record.Generation = 0;
			for (int32 Index = M_NumSent; Index < M_Records.Num(); ++Index)
			{
				auto& Pending = M_Records[Index];
				if (Pending.Kind == Record.Kind && Pending.Address == Record.Address && Pending.Facet == Record.Facet)
				{
					if (not PDMerge::Net::NewerMergeFacet(Record, Pending))
					{
						return;
					}
					// Keep the death marker ahead of a newer Merge state. Roster sends wait for these markers.
					Record.Generation = Pending.Generation;
					if (HasPendingSoldierDeaths() && Pending.Generation != MovedOnce)
					{
						Record.Generation = MovedOnce;
						M_Records.RemoveAt(Index, 1, EAllowShrinking::No);
						break;
					}
					Pending = MoveTemp(Record);
					return;
				}
			}
		}
		M_Records.Add(MoveTemp(Record));
	}
}

bool FRTSNetHostWorldRecords::AddRuntimeActorRecord(const TArray<uint8>& Body)
{
	if (Body.Num() <= 0 || Body.Num() > FRTSNetWorldRecordWire::MaxBodyBytes)
	{
		++M_Stats.RecordsRefused;
		return false;
	}
	FRTSNetWorldRecord Record;
	Record.Kind = ERTSNetWorldRecordKind::RuntimeActor;
	Record.Body = Body;
	M_Records.Add(MoveTemp(Record));
	return true;
}

bool FRTSNetHostWorldRecords::BuildMessage(TArray<uint8>& OutMessage, const int32 MaxBytes)
{
	OutMessage.Reset();
	if (not GetHasUnsent())
	{
		return false;
	}
	FRTSNetWorldRecordWire::Begin(OutMessage);
	int32 NumRecords = 0;
	for (; M_NumSent < M_Records.Num(); ++M_NumSent)
	{
		const FRTSNetWorldRecord& Record = M_Records[M_NumSent];
		const bool bIsRuntimeActor = Record.Kind == ERTSNetWorldRecordKind::RuntimeActor;
		const int32 Before = OutMessage.Num();
		const bool bWasAppended = Record.Kind == ERTSNetWorldRecordKind::ObjectState
			|| Record.Kind == ERTSNetWorldRecordKind::DeathExpected
			? RTSNetWorldRecordsPrivate::AppendObject(OutMessage, Record, MaxBytes)
			: Record.Kind == ERTSNetWorldRecordKind::PoolSlot
			? RTSNetWorldRecordsPrivate::AppendPoolSlot(OutMessage, Record, MaxBytes) : (bIsRuntimeActor
				|| Record.Kind == ERTSNetWorldRecordKind::MissionState || Record.Kind == ERTSNetWorldRecordKind::CoopSupplyBay)
			                          ? FRTSNetWorldRecordWire::TryAppendBody(OutMessage, Record.Body, MaxBytes, Record.Kind)
			                          : FRTSNetWorldRecordWire::TryAppend(OutMessage, Record.Kind, Record.Text, MaxBytes,
			                                                              Record.LevelPackage);
		if (not bWasAppended)
		{
			break;
		}
		if (Record.Kind == ERTSNetWorldRecordKind::ObjectState || Record.Kind == ERTSNetWorldRecordKind::DeathExpected)
		{
			M_Stats.ObjectBytes += OutMessage.Num() - Before;
			M_PendingSoldierDeaths -= Record.Kind == ERTSNetWorldRecordKind::DeathExpected
				&& (Record.Address & 3) == uint8(ERTSNetAddressKind::Soldier) ? 1 : 0;
		}
		M_Stats.RuntimeActorRecords += bIsRuntimeActor ? 1 : 0;
		M_Stats.RuntimeActorRecordBytes += bIsRuntimeActor ? Record.Body.Num() : 0;
		++NumRecords;
		M_Stats.ClassRecords += Record.Kind == ERTSNetWorldRecordKind::ClassInUse ? 1 : 0;
		M_Stats.MapActorRemovedRecords += Record.Kind == ERTSNetWorldRecordKind::MapActorRemoved ? 1 : 0;
		M_Records[M_NumSent] = FRTSNetWorldRecord();
	}
	if (NumRecords == 0)
	{
		// The first record owed does not fit a message of MaxBytes: only with a caller's small limit, as every
		// record that was taken in fits the default one.
		OutMessage.Reset();
		return false;
	}
	// The reliable RPC owns retransmission once the caller hands it this message.
	if (M_NumSent == M_Records.Num())
	{
		M_Records.Reset();
		M_NumSent = 0;
	}
	else if (M_NumSent >= M_Records.Num() / 2)
	{
		M_Records.RemoveAt(0, M_NumSent, EAllowShrinking::No);
		M_NumSent = 0;
	}
	++M_Stats.MessagesBuilt;
	M_Stats.MessageBytesBuilt += OutMessage.Num();
	return true;
}
