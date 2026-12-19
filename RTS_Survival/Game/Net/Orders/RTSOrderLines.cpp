#include "RTSOrderLines.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderCodec.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"

namespace RTSOrderLineWire
{
	using R = ERTSNetRuntimeActorRecord;
	using K = ERTSNetRuntimeActorKind;
	using W = FRTSNetLinePieceWire;
	constexpr int32 CoordinateBytes = 12;
	constexpr int32 StoredSize = CoordinateBytes + W::BytesPerPiece;
	constexpr int32 Prefix = 4;
	constexpr int32 MaxPart = 768;

	void Put(FRTSStartWire& Wire, const FIntVector& Location)
	{
		Wire.Put(uint32(Location.X));
		Wire.Put(uint32(Location.Y));
		Wire.Put(uint32(Location.Z));
	}

	FIntVector Read(FRTSStartWire& Wire)
	{
		const int32 East = int32(Wire.Number());
		const int32 North = int32(Wire.Number());
		return FIntVector(East, North, int32(Wire.Number()));
	}

	bool Offset(const FIntVector& Position, const FIntVector& Origin, FIntVector& Relative)
	{
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const int64 Value = int64(Position[Axis]) - Origin[Axis];
			if (Value < MIN_int16 || Value > MAX_int16)
			{
				return false;
			}
			Relative[Axis] = int32(Value);
		}
		return true;
	}

	bool Restore(FRTSNetLinePiece& Piece, const FIntVector& Origin)
	{
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const int64 Value = int64(Piece.RelativeLocationCm[Axis]) + Origin[Axis];
			if (Value < MIN_int32 || Value > MAX_int32)
			{
				return false;
			}
			Piece.RelativeLocationCm[Axis] = int32(Value);
		}
		return true;
	}

	TArray<uint8> Block(const TArray<FRTSNetLinePiece>& Pieces, int32& First, const uint8 Header)
	{
		FRTSStartWire Wire;
		const auto Origin = Pieces[First].RelativeLocationCm;
		Put(Wire, Origin);
		TArray<FRTSNetLinePiece> Local;
		while (First < Pieces.Num() && Local.Num() < W::MaxPieces)
		{
			auto Piece = Pieces[First];
			if (not Offset(Piece.RelativeLocationCm, Origin, Piece.RelativeLocationCm))
			{
				break;
			}
			Local.Add(Piece);
			++First;
		}
		TArray<uint8> Bytes;
		W::Write(Local, Header, Bytes);
		Wire.Data.Append(Bytes);
		return MoveTemp(Wire.Data);
	}

	struct FPart
	{
		uint32 Version = 0;
		uint16 First = 0;
		uint16 Total = 0;
		uint8 Header = 0;
		TArray<FRTSNetLinePiece> Pieces;
		FRTSNetRuntimeActorRecordData Base;

		bool Decode(const TArray<uint8>& Bytes)
		{
			FRTSStartWire Wire;
			Wire.Data = Bytes;
			if (R(Wire.Read(1)) != RTSOrders::LinePart)
			{
				return false;
			}
			Base.ActorId = Wire.Number();
			Version = Wire.Number();
			Total = uint16(Wire.Read(2));
			First = uint16(Wire.Read(2));
			Base.Kind = K(Wire.Read(1));
			Base.ClassNumber = Wire.Number();
			Base.Record = Base.ClassNumber ? R::Spawned : R::State;
			const FIntVector Origin = Read(Wire);
			if (not Wire.bValid || not Base.ActorId || not Version || not Total || Total > FRTSOrderLines::Limit
				|| First >= Total || (Base.Kind != K::FieldTrench && Base.Kind != K::BarrierLine)
				|| not FRTSNetRuntimeActorWire::TryReadState(Bytes.GetData(), Bytes.Num(), Wire.Cursor, Base.State)
				|| not Base.State.Extra.IsEmpty() || not Bytes.IsValidIndex(Wire.Cursor) || Bytes[Wire.Cursor] > W::MaxPieces
				|| not W::TryRead(Bytes.GetData() + Wire.Cursor, Bytes.Num() - Wire.Cursor, Pieces, Header)
				|| Pieces.IsEmpty() || First + Pieces.Num() > Total)
			{
				return false;
			}
			for (auto& Piece : Pieces)
			{
				if (not Restore(Piece, Origin) || Piece.State > (Base.Kind == K::FieldTrench ? 2 : 3)
					|| not Piece.LengthScaleMilli || (Base.Kind == K::BarrierLine && Piece.Type))
				{
					return false;
				}
			}
			return true;
		}
	};
}

bool FRTSOrderLines::NeedsParts(const TArray<FRTSNetLinePiece>& Pieces)
{
	if (Pieces.Num() > FRTSNetLinePieceWire::MaxPieces)
	{
		return true;
	}
	FIntVector Relative;
	for (const auto& Piece : Pieces)
	{
		if (not RTSOrderLineWire::Offset(Piece.RelativeLocationCm, FIntVector::ZeroValue, Relative))
		{
			return true;
		}
	}
	return false;
}

bool FRTSOrderLines::IsExtended(const TArray<uint8>& Bytes)
{
	return Bytes.Num() >= RTSOrderLineWire::Prefix && Bytes[0] == Extended;
}

void FRTSOrderLines::Store(const TArray<FRTSNetLinePiece>& Pieces, const uint8 HeaderByte, TArray<uint8>& Bytes)
{
	FRTSStartWire Wire;
	if (Pieces.IsEmpty() || Pieces.Num() > Limit)
	{
		Bytes.Reset();
		return;
	}
	Wire.Put(Extended, 1);
	Wire.Put(HeaderByte, 1);
	Wire.Put(Pieces.Num(), 2);
	for (auto Piece : Pieces)
	{
		RTSOrderLineWire::Put(Wire, Piece.RelativeLocationCm);
		Piece.RelativeLocationCm = FIntVector::ZeroValue;
		TArray<uint8> Local;
		FRTSNetLinePieceWire::Write({Piece}, HeaderByte, Local);
		Wire.Data.Append(Local.GetData() + FRTSNetLinePieceWire::HeaderBytes, FRTSNetLinePieceWire::BytesPerPiece);
	}
	Bytes = MoveTemp(Wire.Data);
}

bool FRTSOrderLines::Load(const uint8* Data, const int32 Length, TArray<FRTSNetLinePiece>& Pieces, uint8& HeaderByte)
{
	using namespace RTSOrderLineWire;
	if (not Data || Length < Prefix || Length > Prefix + Limit * StoredSize || Data[0] != Extended)
	{
		return false;
	}
	FRTSStartWire Wire;
	Wire.Data.Append(Data, Length);
	Wire.Cursor = 1;
	HeaderByte = uint8(Wire.Read(1));
	const int32 Count = int32(Wire.Read(2));
	if (not Count || Length != Prefix + Count * StoredSize)
	{
		return false;
	}
	Pieces.Reset(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const auto Origin = Read(Wire);
		TArray<uint8> Local = {1, HeaderByte};
		Local.Append(Data + Wire.Cursor, W::BytesPerPiece);
		Wire.Cursor += W::BytesPerPiece;
		TArray<FRTSNetLinePiece> One;
		if (not W::TryRead(Local.GetData(), Local.Num(), One, HeaderByte) || not Restore(One[0], Origin))
		{
			return false;
		}
		Pieces.Add(One[0]);
	}
	return Wire.Complete();
}

TArray<TArray<uint8>> FRTSOrderLines::Split(const FRTSNetRuntimeActorRecordData& Record, const uint32 Revision)
{
	using namespace RTSOrderLineWire;
	TArray<TArray<uint8>> Result;
	auto State = Record.State;
	TArray<FRTSNetLinePiece> Pieces;
	uint8 HeaderByte = 0;
	if (not Load(State.Extra.GetData(), State.Extra.Num(), Pieces, HeaderByte) || not Revision || not Record.ActorId)
	{
		return Result;
	}
	State.Extra.Reset();
	int32 First = 0;
	while (First < Pieces.Num())
	{
		FRTSStartWire Wire;
		Wire.Put(uint8(RTSOrders::LinePart), 1);
		Wire.Put(Record.ActorId);
		Wire.Put(Revision);
		Wire.Put(Pieces.Num(), 2);
		Wire.Put(First, 2);
		Wire.Put(uint8(Record.Kind), 1);
		Wire.Put(Record.ClassNumber);
		const auto Payload = Block(Pieces, First, HeaderByte);
		Wire.Data.Append(Payload.GetData(), CoordinateBytes);
		FRTSNetRuntimeActorWire::AppendState(Wire.Data, State);
		Wire.Data.Append(Payload.GetData() + CoordinateBytes, Payload.Num() - CoordinateBytes);
		Result.Add(MoveTemp(Wire.Data));
	}
	return Result;
}

bool FRTSOrderLines::Parse(const uint8* Data, const int32 Length, FRTSNetRuntimeActorRecordData& Record)
{
	if (not Data || Length < 1 || Length > RTSOrderLineWire::MaxPart)
	{
		return false;
	}
	RTSOrderLineWire::FPart Part;
	TArray<uint8> Bytes;
	Bytes.Append(Data, Length);
	if (not Part.Decode(Bytes))
	{
		return false;
	}
	Record = MoveTemp(Part.Base);
	Record.Record = RTSOrders::LinePart;
	Record.State.Extra = MoveTemp(Bytes);
	return true;
}

bool FRTSOrderLines::Accept(const FRTSNetRuntimeActorRecordData& Part, FRTSNetRuntimeActorRecordData& Complete)
{
	RTSOrderLineWire::FPart Current;
	Complete = FRTSNetRuntimeActorRecordData();
	if (not Current.Decode(Part.State.Extra) || Current.Base.ActorId != Part.ActorId)
	{
		return false;
	}
	if (Current.Version <= Applied.FindRef(Part.ActorId))
	{
		return true;
	}
	if (not Current.First && (not Id || (Id == Part.ActorId && Version < Current.Version)))
	{
		Id = Part.ActorId;
		Version = Current.Version;
		Total = Current.Total;
		Header = Current.Header;
		Base = Current.Base;
		Staged.Reset();
	}
	if (Id != Part.ActorId || Version != Current.Version || Total != Current.Total || Header != Current.Header
		|| Current.First != Staged.Num() || Base.Kind != Current.Base.Kind || Base.ClassNumber != Current.Base.ClassNumber
		|| Base.State != Current.Base.State)
	{
		return false;
	}
	Staged.Append(Current.Pieces);
	if (Staged.Num() == Total)
	{
		Complete = Base;
		Store(Staged, Header, Complete.State.Extra);
		Applied.Add(Id, Version);
		Id = 0;
		Staged.Reset();
	}
	return true;
}
