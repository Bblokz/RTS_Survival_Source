#include "CoopMissionJournal.h"
#include "Misc/Crc.h"

namespace CoopMissionBytes
{
	constexpr int32 Envelope = 8;
	constexpr int32 PartHeader = 16;
	constexpr int32 RowHeader = 6;
	constexpr uint32 MaxStage = 16;
	constexpr uint32 MaxKey = MAX_uint16;
	constexpr uint32 MaxCounter = 100000000;
	constexpr int32 MaxCoordinate = 10000000;
	constexpr uint32 MaxRate = 16000;
	constexpr uint32 MaxIconPolicy = 2;

	uint64 Key(const ECoopRow Kind, const uint32 Id)
	{
		return (uint64(Kind) << 32) | Id;
	}

	bool ValidId(const ECoopRow Kind, const uint32 Id)
	{
		constexpr uint32 Limits[] =
		{
			0, 1, MaxStage, 64, 32, CoopMissionWire::LastPatrolMarker, MAX_int32, 32, 64, MAX_int32
		};
		return uint8(Kind) < UE_ARRAY_COUNT(Limits) && Id && Id <= Limits[uint8(Kind)];
	}

	template<typename T>
	void Write(TArray<uint8>& Bytes, const T Value)
	{
		for (int32 Index = 0; Index < int32(sizeof(T)); ++Index)
		{
			Bytes.Add(uint8(Value >> (Index * 8)));
		}
	}

	struct FCursor
	{
		const TArray<uint8>& Bytes;
		int32 Position = 0;

		template<typename T>
		T Read()
		{
			T Value = 0;
			for (int32 Index = 0; Index < int32(sizeof(T)); ++Index)
			{
				Value |= T(Bytes[Position++]) << (Index * 8);
			}
			return Value;
		}

		bool Row(FCoopRow& Out)
		{
			if (Bytes.Num() - Position < RowHeader)
			{
				return false;
			}
			Out.Kind = ECoopRow(Read<uint8>());
			Out.Id = Read<uint32>();
			const uint8 Size = Read<uint8>();
			if (Bytes.Num() - Position < Size * 4)
			{
				return false;
			}
			for (int32 Index = 0; Index < Size; ++Index)
			{
				Out.Fields.Add(Read<uint32>());
			}
			return Out.Valid();
		}
	};

	void WriteRow(TArray<uint8>& Bytes, const FCoopRow& Row)
	{
		Write(Bytes, uint8(Row.Kind));
		Write(Bytes, Row.Id);
		Write(Bytes, uint8(Row.Fields.Num()));
		for (const uint32 Field : Row.Fields)
		{
			Write(Bytes, Field);
		}
	}

	bool Plate(const TArray<uint32>& Values)
	{
		using R = FCoopRow;
		return Values.Num() == R::PlateSize && Values[R::Parent] <= MaxStage && Values[R::Order] <= MAX_uint8
			&& Values[R::State] <= uint32(ECoopStageState::Failed) && Values[R::Visible] <= 1
			&& Values[R::Title] && Values[R::Title] <= MaxKey && Values[R::Description] <= MaxKey
			&& Values[R::Progress] <= MaxCounter && Values[R::Target] <= MaxCounter;
	}

	bool Marker(const TArray<uint32>& Values)
	{
		using R = FCoopRow;
		if (Values.Num() != R::MarkerSize || Values[R::OwnerStage] > MaxStage || not Values[R::Icon]
			|| Values[R::Icon] > MaxKey || Values[R::Label] > MaxKey || Values[R::Policy] > MaxIconPolicy
			|| Values[R::Expiry] > CoopMissionWire::MaxTime)
		{
			return false;
		}
		if (Values[R::Policy])
		{
			return (Values[R::AddressLow] || Values[R::AddressHigh]) && Values[R::Incarnation]
				&& not Values[R::X] && not Values[R::Y];
		}
		return not Values[R::AddressLow] && not Values[R::AddressHigh] && not Values[R::Incarnation]
			&& FMath::Abs(int64(int32(Values[R::X]))) <= MaxCoordinate
			&& FMath::Abs(int64(int32(Values[R::Y]))) <= MaxCoordinate;
	}

	bool Film(const TArray<uint32>& Values)
	{
		using R = FCoopRow;
		return Values.Num() == R::FilmSize && Values[R::FilmKey] && Values[R::FilmKey] <= 3
			&& Values[R::FilmPhase] <= 4 && Values[R::Votes] <= 3 && Values[R::Segment] <= MAX_uint8
			&& Values[R::Begin] <= Values[R::End] && Values[R::End] <= CoopMissionWire::MaxTime
			&& (not Values[R::Skip] || (Values[R::Skip] >= Values[R::Begin] && Values[R::Skip] <= Values[R::End]))
			&& Values[R::Subtitle] <= MaxKey && Values[R::From] <= Values[R::Until] && Values[R::Until] <= Values[R::End]
			&& bool(Values[R::SubjectLow] || Values[R::SubjectHigh]) == bool(Values[R::Life]);
	}

	bool Header(const FCoopMissionCodec& Packet)
	{
		if (not Packet.Revision || Packet.Stamp > CoopMissionWire::MaxTime || not Packet.Transaction)
		{
			return false;
		}
		if (Packet.Kind == ECoopPacket::Delta)
		{
			return Packet.Base && Packet.Base + 1 == Packet.Revision && Packet.Transaction == Packet.Revision;
		}
		return (Packet.Kind == ECoopPacket::Full && not Packet.Base && Packet.Transaction == Packet.Revision)
			|| (Packet.Kind == ECoopPacket::Cue && Packet.Base == Packet.Revision);
	}
}

uint64 FCoopRow::Key() const
{
	return CoopMissionBytes::Key(Kind == ECoopRow::Remove && Fields.Num() == 1 ? ECoopRow(Fields[0]) : Kind, Id);
}

bool FCoopRow::Valid() const
{
	using namespace CoopMissionBytes;
	using namespace CoopMissionWire;
	if (Kind == ECoopRow::Remove)
	{
		return Fields.Num() == 1 && Fields[0] > uint32(ECoopRow::Stage) && Fields[0] < uint32(ECoopRow::Cue)
			&& ValidId(ECoopRow(Fields[0]), Id);
	}
	if (not ValidId(Kind, Id))
	{
		return false;
	}
	switch (Kind)
	{
	case ECoopRow::Match:
		return Fields.Num() == MatchSize && Fields[Active] <= MAX_uint16 && Fields[HostHQ] <= 3 && Fields[GuestHQ] <= 3
			&& Fields[Alarm] <= 4 && Fields[AlarmMs] <= MaxTime && Fields[Phase] <= 2 && Fields[Result] <= 2
			&& Fields[Reason] <= 3 && Fields[Watermark] <= MaxTime && Fields[Discoveries] <= MAX_uint16;
	case ECoopRow::Stage:
	case ECoopRow::Objective:
		return Plate(Fields);
	case ECoopRow::Timer:
		return Fields.Num() == TimerSize && Fields[Stage] <= MaxStage && Fields[Start] <= Fields[Deadline]
			&& Fields[Deadline] <= MaxTime && Fields[Duration] <= MaxTime && Fields[Elapsed] <= Fields[Duration]
			&& Fields[Rate] <= MaxRate && Fields[Held] <= 1;
	case ECoopRow::Marker:
		return Marker(Fields);
	case ECoopRow::Film:
		return Film(Fields);
	case ECoopRow::Cue:
	case ECoopRow::Loop:
		return Fields.Num() == CueSize && Fields[Type] && Fields[Type] <= 8 && Fields[Asset] && Fields[Asset] <= MaxKey
			&& Fields[Speaker] <= MaxKey && Fields[Anchor] <= MaxKey && Fields[At] <= Fields[Expires] && Fields[Expires] <= MaxTime;
	case ECoopRow::Grant:
		return Fields.Num() == GrantSize && Fields[Recipient] >= 1 && Fields[Recipient] <= 2
			&& Fields[GrantedAt] <= MaxTime && Fields[Reward] && Fields[Reward] <= MaxKey;
	default:
		return false;
	}
}

uint32 FCoopRow::DisplayElapsed(const uint32 Now) const
{
	if (Kind != ECoopRow::Timer || not Valid())
	{
		return 0;
	}
	const uint32 Delta = Fields[Held] || Now <= Fields[Start] ? 0 : Now - Fields[Start];
	return uint32(FMath::Min<uint64>(Fields[Duration], Fields[Elapsed] + uint64(Delta) * Fields[Rate] / CoopMissionWire::NormalRate));
}

bool FCoopMissionCodec::Encode(CoopMissionWire::FParts& Out) const
{
	using namespace CoopMissionBytes;
	using namespace CoopMissionWire;
	if (Rows.IsEmpty() || not Header(*this))
	{
		return false;
	}
	FParts Chunks;
	int32 Total = 0;
	uint64 Last = 0;
	for (const FCoopRow& Row : Rows)
	{
		if (not Row.Valid() || Row.Key() <= Last || (Kind == ECoopPacket::Cue) != (Row.Kind == ECoopRow::Cue)
			|| (Kind == ECoopPacket::Full && Row.Kind == ECoopRow::Remove))
		{
			return false;
		}
		Last = Row.Key();
		const int32 Size = RowHeader + Row.Fields.Num() * 4;
		if (Chunks.IsEmpty() || Chunks.Last().Num() + Size > MaxPayload)
		{
			Chunks.AddDefaulted_GetRef().SetNumZeroed(PartHeader);
			Total += PartHeader;
		}
		Total += Size;
		if (Total > MaxAssembly || Chunks.Num() > MaxParts)
		{
			return false;
		}
		++Chunks.Last()[PartHeader - 1];
		WriteRow(Chunks.Last(), Row);
	}
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		const TArray<uint8>& Chunk = Chunks[Index];
		TArray<uint8>& Body = Out.AddDefaulted_GetRef();
		Write(Body, Schema);
		Write(Body, Revision);
		Write(Body, uint16(Chunk.Num()));
		Write(Body, uint8(Kind));
		Write(Body, Base);
		Write(Body, Transaction);
		Write(Body, uint8(Index));
		Write(Body, uint8(Chunks.Num()));
		Write(Body, Stamp);
		Body.Append(Chunk.GetData() + PartHeader - 1, Chunk.Num() - PartHeader + 1);
	}
	return true;
}

bool FCoopMissionCodec::Decode(const TArray<uint8>& Bytes, FCoopMissionCodec& Out, uint8& Index, uint8& Count)
{
	using namespace CoopMissionBytes;
	using namespace CoopMissionWire;
	if (Bytes.Num() < Envelope + PartHeader || Bytes.Num() > Envelope + MaxPayload)
	{
		return false;
	}
	FCursor Cursor{Bytes};
	if (Cursor.Read<uint16>() != Schema)
	{
		return false;
	}
	Out.Rows.Reset();
	Out.Revision = Cursor.Read<uint32>();
	if (Cursor.Read<uint16>() != Bytes.Num() - Envelope)
	{
		return false;
	}
	Out.Kind = ECoopPacket(Cursor.Read<uint8>());
	Out.Base = Cursor.Read<uint32>();
	Out.Transaction = Cursor.Read<uint32>();
	Index = Cursor.Read<uint8>();
	Count = Cursor.Read<uint8>();
	Out.Stamp = Cursor.Read<uint32>();
	const uint8 Num = Cursor.Read<uint8>();
	if (not Num || Count > MaxParts || Index >= Count || not Header(Out))
	{
		return false;
	}
	for (int32 Position = 0; Position < Num; ++Position)
	{
		if (not Cursor.Row(Out.Rows.AddDefaulted_GetRef()))
		{
			return false;
		}
	}
	return Cursor.Position == Bytes.Num();
}

uint32 FCoopMissionCodec::Digest(const FCoopRows& State)
{
	TArray<uint64> Keys;
	State.GetKeys(Keys);
	Keys.Sort();
	TArray<uint8> Bytes;
	for (const uint64 Key : Keys)
	{
		CoopMissionBytes::WriteRow(Bytes, State.FindChecked(Key));
	}
	return FCrc::MemCrc32(Bytes.GetData(), Bytes.Num());
}
