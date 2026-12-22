// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetRuntimeActorRecords.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderCodec.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderLines.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTSNetLinePieces.h"

#include "Containers/StringConv.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"

namespace RTSNetRuntimeActorRecordsPrivate
{
	void AppendNumber(TArray<uint8>& InOutBytes, const uint64 Value)
	{
		uint8 NumberBytes[FRTSNetUnitIdWire::MaxBytes];
		FRTSNetUnitId Number;
		Number.Value = Value;
		const int32 NumNumberBytes = FRTSNetUnitIdWire::Write(Number, NumberBytes);
		InOutBytes.Append(NumberBytes, NumNumberBytes);
	}

	void AppendUint16(TArray<uint8>& InOutBytes, const uint16 Value)
	{
		InOutBytes.Add(static_cast<uint8>(Value & 0xFF));
		InOutBytes.Add(static_cast<uint8>(Value >> 8));
	}

	void AppendInt32(TArray<uint8>& InOutBytes, const int32 Value)
	{
		const uint32 Bits = static_cast<uint32>(Value);
		InOutBytes.Add(static_cast<uint8>(Bits & 0xFF));
		InOutBytes.Add(static_cast<uint8>((Bits >> 8) & 0xFF));
		InOutBytes.Add(static_cast<uint8>((Bits >> 16) & 0xFF));
		InOutBytes.Add(static_cast<uint8>((Bits >> 24) & 0xFF));
	}

	/** @return False when the text is too long, or empty where none may be; nothing was appended then. */
	bool TryAppendText(TArray<uint8>& InOutBytes, const FString& Text, const int32 MaxTextBytes, const bool bMayBeEmpty)
	{
		const FTCHARToUTF8 Utf8(*Text);
		if (Utf8.Length() > MaxTextBytes || (Utf8.Length() <= 0 && not bMayBeEmpty))
		{
			return false;
		}
		AppendNumber(InOutBytes, static_cast<uint64>(Utf8.Length()));
		InOutBytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		return true;
	}

	/** @brief A cursor over bytes off the network: every read says whether the bytes were there. */
	struct FReader
	{
		const uint8* Bytes = nullptr;
		int32 NumBytes = 0;
		int32 Offset = 0;

		bool TryReadByte(uint8& OutValue)
		{
			if (Offset >= NumBytes)
			{
				return false;
			}
			OutValue = Bytes[Offset++];
			return true;
		}

		bool TryReadUint16(uint16& OutValue)
		{
			if (NumBytes - Offset < 2)
			{
				return false;
			}
			OutValue = static_cast<uint16>(Bytes[Offset] | (Bytes[Offset + 1] << 8));
			Offset += 2;
			return true;
		}

		bool TryReadInt32(int32& OutValue)
		{
			if (NumBytes - Offset < 4)
			{
				return false;
			}
			const uint32 Bits = static_cast<uint32>(Bytes[Offset]) | (static_cast<uint32>(Bytes[Offset + 1]) << 8)
				| (static_cast<uint32>(Bytes[Offset + 2]) << 16) | (static_cast<uint32>(Bytes[Offset + 3]) << 24);
			OutValue = static_cast<int32>(Bits);
			Offset += 4;
			return true;
		}

		/** @return False for a number above MaxValue too: no id, class number or length is larger. */
		bool TryReadNumber(uint32& OutValue, const uint32 MaxValue = MAX_uint32)
		{
			FRTSNetUnitId Number;
			int32 NumNumberBytes = 0;
			if (not FRTSNetUnitIdWire::TryRead(Bytes + Offset, NumBytes - Offset, Number, NumNumberBytes)
				|| Number.Value > static_cast<uint64>(MaxValue))
			{
				return false;
			}
			Offset += NumNumberBytes;
			OutValue = static_cast<uint32>(Number.Value);
			return true;
		}

		bool TryReadText(FString& OutText, const int32 MaxTextBytes, const bool bMayBeEmpty)
		{
			uint32 Length = 0;
			if (not TryReadNumber(Length, static_cast<uint32>(MaxTextBytes)))
			{
				return false;
			}
			const int32 NumTextBytes = static_cast<int32>(Length);
			if ((NumTextBytes == 0 && not bMayBeEmpty) || NumTextBytes > NumBytes - Offset)
			{
				return false;
			}
			OutText = FString::ConstructFromPtrSize(reinterpret_cast<const UTF8CHAR*>(Bytes + Offset), NumTextBytes);
			Offset += NumTextBytes;
			return true;
		}
	};

	bool GetIsKnownActorKind(const uint8 KindByte)
	{
		return KindByte > static_cast<uint8>(ERTSNetRuntimeActorKind::None)
			&& KindByte < static_cast<uint8>(ERTSNetRuntimeActorKind::Count);
	}

	int32 ClampScaleMilli(const double Scale)
	{
		return FMath::Clamp(FMath::RoundToInt32(Scale * 1000.0), 0, FRTSNetRuntimeActorWire::LargestScaleMilli);
	}
}

bool FRTSNetRuntimeActorState::operator==(const FRTSNetRuntimeActorState& Other) const
{
	return LocationCm == Other.LocationCm && Yaw == Other.Yaw && Pitch == Other.Pitch && Roll == Other.Roll
		&& ScaleMilli == Other.ScaleMilli && OwningPlayer == Other.OwningPlayer && bIsHidden == Other.bIsHidden
		&& bIsMoving == Other.bIsMoving && Status == Other.Status && Progress == Other.Progress
		&& LevelPlusOne == Other.LevelPlusOne && Extra == Other.Extra;
}

void FRTSNetRuntimeActorWire::AppendState(TArray<uint8>& InOutBytes, const FRTSNetRuntimeActorState& State)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	const bool bHasPitchRoll = State.Pitch != 0 || State.Roll != 0;
	const bool bHasScale = State.ScaleMilli != FIntVector(1000, 1000, 1000);
	const bool bHasOwner = State.OwningPlayer != 0;
	const bool bHasLife = State.Status != 0 || State.Progress != 0 || State.LevelPlusOne != 0;
	// An extra over the limit is not sent at all: half of one would be read as something else.
	const bool bHasExtra = State.Extra.Num() > 0 && State.Extra.Num() <= MaxExtraBytes;
	uint8 Flags = 0;
	Flags |= bHasPitchRoll ? FlagHasPitchRoll : 0;
	Flags |= bHasScale ? FlagHasScale : 0;
	Flags |= bHasOwner ? FlagHasOwner : 0;
	Flags |= bHasLife ? FlagHasLife : 0;
	Flags |= bHasExtra ? FlagHasExtra : 0;
	Flags |= State.bIsHidden ? FlagIsHidden : 0;
	Flags |= State.bIsMoving ? FlagIsMoving : 0;
	InOutBytes.Add(Flags);
	AppendInt32(InOutBytes, State.LocationCm.X);
	AppendInt32(InOutBytes, State.LocationCm.Y);
	AppendInt32(InOutBytes, State.LocationCm.Z);
	AppendUint16(InOutBytes, State.Yaw);
	if (bHasPitchRoll)
	{
		AppendUint16(InOutBytes, State.Pitch);
		AppendUint16(InOutBytes, State.Roll);
	}
	if (bHasScale)
	{
		AppendUint16(InOutBytes, static_cast<uint16>(FMath::Clamp(State.ScaleMilli.X, 0, LargestScaleMilli)));
		AppendUint16(InOutBytes, static_cast<uint16>(FMath::Clamp(State.ScaleMilli.Y, 0, LargestScaleMilli)));
		AppendUint16(InOutBytes, static_cast<uint16>(FMath::Clamp(State.ScaleMilli.Z, 0, LargestScaleMilli)));
	}
	if (bHasOwner)
	{
		InOutBytes.Add(State.OwningPlayer);
	}
	if (bHasLife)
	{
		InOutBytes.Add(State.Status);
		InOutBytes.Add(State.Progress);
		InOutBytes.Add(State.LevelPlusOne);
	}
	if (bHasExtra)
	{
		AppendNumber(InOutBytes, static_cast<uint64>(State.Extra.Num()));
		InOutBytes.Append(State.Extra);
	}
}

bool FRTSNetRuntimeActorWire::TryReadState(const uint8* Bytes, const int32 NumBytes, int32& InOutOffset,
                                           FRTSNetRuntimeActorState& OutState)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	FReader Reader{Bytes, NumBytes, InOutOffset};
	OutState = FRTSNetRuntimeActorState();
	uint8 Flags = 0;
	if (not Reader.TryReadByte(Flags) || (Flags & ~KnownFlags) != 0)
	{
		return false;
	}
	if (not Reader.TryReadInt32(OutState.LocationCm.X) || not Reader.TryReadInt32(OutState.LocationCm.Y)
		|| not Reader.TryReadInt32(OutState.LocationCm.Z) || not Reader.TryReadUint16(OutState.Yaw))
	{
		return false;
	}
	if ((Flags & FlagHasPitchRoll) != 0
		&& (not Reader.TryReadUint16(OutState.Pitch) || not Reader.TryReadUint16(OutState.Roll)))
	{
		return false;
	}
	if ((Flags & FlagHasScale) != 0)
	{
		uint16 ScaleX = 0;
		uint16 ScaleY = 0;
		uint16 ScaleZ = 0;
		if (not Reader.TryReadUint16(ScaleX) || not Reader.TryReadUint16(ScaleY) || not Reader.TryReadUint16(ScaleZ))
		{
			return false;
		}
		OutState.ScaleMilli = FIntVector(ScaleX, ScaleY, ScaleZ);
	}
	if (((Flags & FlagHasOwner) != 0 && not Reader.TryReadByte(OutState.OwningPlayer))
		|| not FRTSMatchSlots::ValidWireOwner(OutState.OwningPlayer))
	{
		return false;
	}
	if ((Flags & FlagHasLife) != 0
		&& (not Reader.TryReadByte(OutState.Status) || not Reader.TryReadByte(OutState.Progress)
			|| not Reader.TryReadByte(OutState.LevelPlusOne)))
	{
		return false;
	}
	if ((Flags & FlagHasExtra) != 0)
	{
		uint32 NumExtraBytes = 0;
		if (not Reader.TryReadNumber(NumExtraBytes, static_cast<uint32>(MaxExtraBytes)) || NumExtraBytes == 0
			|| static_cast<int32>(NumExtraBytes) > Reader.NumBytes - Reader.Offset)
		{
			return false;
		}
		OutState.Extra.Append(Bytes + Reader.Offset, static_cast<int32>(NumExtraBytes));
		Reader.Offset += static_cast<int32>(NumExtraBytes);
	}
	OutState.bIsHidden = (Flags & FlagIsHidden) != 0;
	OutState.bIsMoving = (Flags & FlagIsMoving) != 0;
	InOutOffset = Reader.Offset;
	return true;
}

bool FRTSNetRuntimeActorWire::MakeClassBody(const uint32 ClassNumber, const FString& ClassPath, TArray<uint8>& OutBody)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	OutBody.Reset();
	OutBody.Add(static_cast<uint8>(ERTSNetRuntimeActorRecord::Class));
	AppendNumber(OutBody, ClassNumber);
	if (not TryAppendText(OutBody, ClassPath, MaxClassPathBytes, false))
	{
		OutBody.Reset();
		return false;
	}
	return true;
}

void FRTSNetRuntimeActorWire::MakeSpawnedBody(const uint32 ActorId, const ERTSNetRuntimeActorKind Kind,
                                              const uint32 ClassNumber, const FRTSNetRuntimeActorState& State,
                                              TArray<uint8>& OutBody)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	OutBody.Reset();
	OutBody.Add(static_cast<uint8>(ERTSNetRuntimeActorRecord::Spawned));
	AppendNumber(OutBody, ActorId);
	OutBody.Add(static_cast<uint8>(Kind));
	AppendNumber(OutBody, ClassNumber);
	AppendState(OutBody, State);
}

void FRTSNetRuntimeActorWire::MakeStateBody(const uint32 ActorId, const FRTSNetRuntimeActorState& State,
                                            TArray<uint8>& OutBody)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	OutBody.Reset();
	OutBody.Add(static_cast<uint8>(ERTSNetRuntimeActorRecord::State));
	AppendNumber(OutBody, ActorId);
	AppendState(OutBody, State);
}

namespace RTSNetRuntimeActorRecordsPrivate
{
	constexpr int32 PairBytes = 2;
	constexpr uint8 LastBarrierState = 3;
	constexpr uint8 LastTrenchState = 2;

	bool IsLayout(const TArray<uint8>& Layout)
	{
		using Wire = FRTSNetLinePieceWire;
		return Layout.Num() >= Wire::HeaderBytes && Layout[0] <= Wire::MaxPieces
			&& Layout.Num() == Wire::HeaderBytes + Layout[0] * Wire::BytesPerPiece;
	}

	int32 StateOffset(const int32 Index)
	{
		// The type byte precedes the state.
		return FRTSNetLinePieceWire::HeaderBytes + Index * FRTSNetLinePieceWire::BytesPerPiece + 1;
	}

	bool AreValidPairs(const uint8* Bytes, const int32 Count, const int32 Limit, const uint8 LastState)
	{
		if (Count <= 0 || Count % PairBytes != 0 || Count > Limit * PairBytes)
		{
			return false;
		}
		int32 Previous = INDEX_NONE;
		for (int32 Offset = 0; Offset < Count; Offset += PairBytes)
		{
			if (Bytes[Offset] <= Previous || Bytes[Offset] >= Limit || Bytes[Offset + 1] > LastState)
			{
				return false;
			}
			Previous = Bytes[Offset];
		}
		return true;
	}

	bool ReadChanges(FReader& Reader, FRTSNetRuntimeActorRecordData& OutData)
	{
		OutData.Record = ERTSNetRuntimeActorRecord::PieceChanges;
		if (not Reader.TryReadNumber(OutData.ActorId) || OutData.ActorId == 0)
		{
			return false;
		}
		const int32 Remaining = Reader.NumBytes - Reader.Offset;
		const uint8* const Pairs = Reader.Bytes + Reader.Offset;
		if (not AreValidPairs(Pairs, Remaining, FRTSNetLinePieceWire::MaxPieces, LastBarrierState))
		{
			return false;
		}
		OutData.State.Extra.Append(Pairs, Remaining);
		Reader.Offset += Remaining;
		return true;
	}
}

bool FRTSNetRuntimeActorWire::TryMakePieceChanges(const uint32 ActorId, const FRTSNetRuntimeActorState& Previous,
                                                  const FRTSNetRuntimeActorState& Current, TArray<uint8>& OutBody)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	if (not IsLayout(Current.Extra) || Previous.Extra.Num() != Current.Extra.Num())
	{
		return false;
	}
	FRTSNetRuntimeActorState Merged = Previous;
	OutBody.Reset();
	OutBody.Add(static_cast<uint8>(ERTSNetRuntimeActorRecord::PieceChanges));
	AppendNumber(OutBody, ActorId);
	const int32 PrefixSize = OutBody.Num();
	for (uint8 Index = 0; Index < Current.Extra[0]; ++Index)
	{
		const int32 Offset = StateOffset(Index);
		if (Merged.Extra[Offset] == Current.Extra[Offset])
		{
			continue;
		}
		Merged.Extra[Offset] = Current.Extra[Offset];
		OutBody.Add(Index);
		OutBody.Add(Current.Extra[Offset]);
	}
	return OutBody.Num() > PrefixSize && Merged == Current;
}

bool FRTSNetRuntimeActorWire::ApplyPieceChanges(const ERTSNetRuntimeActorKind Kind, const TArray<uint8>& Changes,
                                                TArray<uint8>& InOutLayout)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	const bool bTrench = Kind == ERTSNetRuntimeActorKind::FieldTrench;
	if ((not bTrench && Kind != ERTSNetRuntimeActorKind::BarrierLine) || not IsLayout(InOutLayout)
		|| not AreValidPairs(Changes.GetData(), Changes.Num(), InOutLayout[0], bTrench ? LastTrenchState : LastBarrierState))
	{
		return false;
	}
	for (int32 Offset = 0; Offset < Changes.Num(); Offset += PairBytes)
	{
		InOutLayout[StateOffset(Changes[Offset])] = Changes[Offset + 1];
	}
	return true;
}

void FRTSNetRuntimeActorWire::MakeRemovedBody(const uint32 ActorId, TArray<uint8>& OutBody)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	OutBody.Reset();
	OutBody.Add(static_cast<uint8>(ERTSNetRuntimeActorRecord::Removed));
	AppendNumber(OutBody, ActorId);
}

bool FRTSNetRuntimeActorWire::MakeMapActorOwnerBody(const FString& LevelPackage, const FString& ActorName,
                                                    const uint8 OwningPlayer, TArray<uint8>& OutBody)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	OutBody.Reset();
	OutBody.Add(static_cast<uint8>(ERTSNetRuntimeActorRecord::MapActorOwner));
	if (not TryAppendText(OutBody, LevelPackage, MaxLevelNameBytes, true)
		|| not TryAppendText(OutBody, ActorName, MaxActorNameBytes, false))
	{
		OutBody.Reset();
		return false;
	}
	OutBody.Add(OwningPlayer);
	return true;
}

bool FRTSNetRuntimeActorWire::TryReadBody(const uint8* Bytes, const int32 NumBytes, FRTSNetRuntimeActorRecordData& OutData)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	OutData = FRTSNetRuntimeActorRecordData();
	if (Bytes == nullptr || NumBytes < 1 || NumBytes > MaxBodyBytes)
	{
		return false;
	}
	FReader Reader{Bytes, NumBytes, 1};
	bool bWasRead = false;
	switch (Bytes[0])
	{
	case static_cast<uint8>(ERTSNetRuntimeActorRecord::Class):
		OutData.Record = ERTSNetRuntimeActorRecord::Class;
		bWasRead = Reader.TryReadNumber(OutData.ClassNumber) && Reader.TryReadText(OutData.Text, MaxClassPathBytes, false);
		break;
	case static_cast<uint8>(ERTSNetRuntimeActorRecord::Spawned):
		{
			OutData.Record = ERTSNetRuntimeActorRecord::Spawned;
			uint8 KindByte = 0;
			bWasRead = Reader.TryReadNumber(OutData.ActorId) && OutData.ActorId != 0 && Reader.TryReadByte(KindByte)
				&& GetIsKnownActorKind(KindByte) && Reader.TryReadNumber(OutData.ClassNumber)
				&& TryReadState(Bytes, NumBytes, Reader.Offset, OutData.State);
			OutData.Kind = static_cast<ERTSNetRuntimeActorKind>(KindByte);
			break;
		}
	case static_cast<uint8>(ERTSNetRuntimeActorRecord::State):
		OutData.Record = ERTSNetRuntimeActorRecord::State;
		bWasRead = Reader.TryReadNumber(OutData.ActorId) && OutData.ActorId != 0
			&& TryReadState(Bytes, NumBytes, Reader.Offset, OutData.State);
		break;
	case static_cast<uint8>(RTSOrders::LinePart):
		return FRTSOrderLines::Parse(Bytes, NumBytes, OutData);
	case static_cast<uint8>(ERTSNetRuntimeActorRecord::PieceChanges):
		bWasRead = ReadChanges(Reader, OutData);
		break;
	case static_cast<uint8>(ERTSNetRuntimeActorRecord::Removed):
		OutData.Record = ERTSNetRuntimeActorRecord::Removed;
		bWasRead = Reader.TryReadNumber(OutData.ActorId) && OutData.ActorId != 0;
		break;
	case static_cast<uint8>(ERTSNetRuntimeActorRecord::MapActorOwner):
		OutData.Record = ERTSNetRuntimeActorRecord::MapActorOwner;
		bWasRead = Reader.TryReadText(OutData.LevelPackage, MaxLevelNameBytes, true)
			&& Reader.TryReadText(OutData.Text, MaxActorNameBytes, false) && Reader.TryReadByte(OutData.OwningPlayer)
			&& FRTSMatchSlots::ValidWireOwner(OutData.OwningPlayer);
		break;
	default:
		return false;
	}
	// Bytes left over are another format's: nothing of the record is trusted.
	return bWasRead && Reader.Offset == NumBytes;
}

FTransform FRTSNetRuntimeActorWire::MakeTransform(const FRTSNetRuntimeActorState& State)
{
	const FRotator Rotation(FRotator::DecompressAxisFromShort(State.Pitch), FRotator::DecompressAxisFromShort(State.Yaw),
	                        FRotator::DecompressAxisFromShort(State.Roll));
	const FVector Scale(State.ScaleMilli.X / 1000.0, State.ScaleMilli.Y / 1000.0, State.ScaleMilli.Z / 1000.0);
	return FTransform(Rotation, FVector(State.LocationCm.X, State.LocationCm.Y, State.LocationCm.Z), Scale);
}

void FRTSNetRuntimeActorWire::SetTransform(FRTSNetRuntimeActorState& InOutState, const FTransform& Transform)
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	const FVector Location = Transform.GetLocation();
	InOutState.LocationCm = FIntVector(FMath::RoundToInt32(Location.X), FMath::RoundToInt32(Location.Y),
	                                   FMath::RoundToInt32(Location.Z));
	const FRotator Rotation = Transform.Rotator();
	InOutState.Yaw = FRotator::CompressAxisToShort(Rotation.Yaw);
	InOutState.Pitch = FRotator::CompressAxisToShort(Rotation.Pitch);
	InOutState.Roll = FRotator::CompressAxisToShort(Rotation.Roll);
	const FVector Scale = Transform.GetScale3D();
	InOutState.ScaleMilli = FIntVector(ClampScaleMilli(Scale.X), ClampScaleMilli(Scale.Y), ClampScaleMilli(Scale.Z));
}

void FRTSNetCargoCar::AppendTo(TArray<uint8>& Bytes) const
{
	RTSNetRuntimeActorRecordsPrivate::AppendNumber(Bytes, Mesh);
	RTSNetRuntimeActorRecordsPrivate::AppendNumber(Bytes, Cargo);
	FRTSNetRuntimeActorWire::AppendState(Bytes, Pose);
}

bool FRTSNetCargoCar::Decode(const TArray<uint8>& Bytes, TArray<FRTSNetCargoCar>& Cars)
{
	Cars.Reset();
	if (Bytes.IsEmpty() || Bytes.Num() > FRTSNetRuntimeActorWire::MaxExtraBytes)
	{
		return false;
	}
	RTSNetRuntimeActorRecordsPrivate::FReader Reader{Bytes.GetData(), Bytes.Num()};
	while (Reader.Offset < Reader.NumBytes)
	{
		FRTSNetCargoCar& Car = Cars.AddDefaulted_GetRef();
		if (not Reader.TryReadNumber(Car.Mesh) || Car.Mesh == 0 || not Reader.TryReadNumber(Car.Cargo)
			|| not FRTSNetRuntimeActorWire::TryReadState(Reader.Bytes, Reader.NumBytes, Reader.Offset, Car.Pose)
			|| not Car.Pose.Extra.IsEmpty())
		{
			Cars.Reset();
			return false;
		}
	}
	return true;
}

void FRTSNetPositionLink::Write(TArray<uint8>& Bytes) const
{
	using namespace RTSNetRuntimeActorRecordsPrivate;
	Bytes.Reset();
	AppendNumber(Bytes, Line);
	AppendNumber(Bytes, static_cast<uint32>(Piece));
	for (const auto& Cost : Paid)
	{
		Bytes.Add(Cost.Key);
		AppendNumber(Bytes, Cost.Value);
	}
}

bool FRTSNetPositionLink::Read(const TArray<uint8>& Bytes)
{
	RTSNetRuntimeActorRecordsPrivate::FReader Reader{Bytes.GetData(), Bytes.Num()};
	uint32 Index = 0;
	Paid.Reset();
	if (Bytes.IsEmpty() || not Reader.TryReadNumber(Line) || not Reader.TryReadNumber(Index, MAX_int32))
	{
		return false;
	}
	Piece = static_cast<int32>(Index);
	while (Reader.Offset < Reader.NumBytes)
	{
		uint8 Resource = 0;
		uint32 Amount = 0;
		if (not Reader.TryReadByte(Resource) || Paid.Contains(Resource) || not Reader.TryReadNumber(Amount, MAX_int32))
		{
			return false;
		}
		Paid.Add(Resource, static_cast<int32>(Amount));
	}
	return true;
}

bool RTSNetGlider::Decode(const FRTSNetRuntimeActorState& State, FTransform& TugPose, FVector& Touchdown)
{
	const bool bReleasedTug = (State.Status & Tug) && not (State.Status & Cable);
	int32 Offset = 0;
	FRTSNetRuntimeActorState Aircraft;
	FRTSNetRuntimeActorState Ground;
	if ((State.Status & ~(Skidding | Cable | Tug)) != 0
		|| (bReleasedTug && not FRTSNetRuntimeActorWire::TryReadState(State.Extra.GetData(), State.Extra.Num(), Offset, Aircraft))
		|| ((State.Status & Skidding) && not FRTSNetRuntimeActorWire::TryReadState(State.Extra.GetData(), State.Extra.Num(), Offset, Ground))
		|| Offset != State.Extra.Num())
	{
		return false;
	}
	TugPose = FRTSNetRuntimeActorWire::MakeTransform(Aircraft);
	Touchdown = FRTSNetRuntimeActorWire::MakeTransform(Ground).GetLocation();
	return true;
}
