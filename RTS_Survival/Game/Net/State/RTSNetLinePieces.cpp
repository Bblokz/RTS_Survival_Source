// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetLinePieces.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderLines.h"

namespace RTSNetLinePiecesPrivate
{
	constexpr int32 LargestOffsetCm = MAX_int32;
	constexpr double YawStepsPerDegree = 65536.0 / 360.0;

	void AppendUint16(TArray<uint8>& InOutBytes, const uint16 Value)
	{
		InOutBytes.Add(static_cast<uint8>(Value & 0xFF));
		InOutBytes.Add(static_cast<uint8>(Value >> 8));
	}

	uint16 ReadUint16(const uint8* Bytes)
	{
		return static_cast<uint16>(Bytes[0] | (Bytes[1] << 8));
	}

	int32 ClampOffset(const double Centimetres)
	{
		return FMath::Clamp(FMath::RoundToInt32(Centimetres), -LargestOffsetCm, LargestOffsetCm);
	}

	int8 ToHalfDegrees(const double Degrees)
	{
		return static_cast<int8>(FMath::Clamp(FMath::RoundToInt32(FRotator::NormalizeAxis(Degrees) * 2.0), -127, 127));
	}
}

bool FRTSNetLinePiece::operator==(const FRTSNetLinePiece& Other) const
{
	return Type == Other.Type && State == Other.State && RelativeLocationCm == Other.RelativeLocationCm
		&& Yaw == Other.Yaw && PitchHalfDegrees == Other.PitchHalfDegrees && RollHalfDegrees == Other.RollHalfDegrees
		&& LengthScaleMilli == Other.LengthScaleMilli && RiseDeciSeconds == Other.RiseDeciSeconds;
}

void FRTSNetLinePiece::SetGroundTransform(const FTransform& GroundTransform, const FVector& LineLocation)
{
	using namespace RTSNetLinePiecesPrivate;
	const FVector Relative = GroundTransform.GetLocation() - LineLocation;
	RelativeLocationCm = FIntVector(ClampOffset(Relative.X), ClampOffset(Relative.Y), ClampOffset(Relative.Z));
	const FRotator Rotation = GroundTransform.Rotator();
	const double YawDegrees = FRotator::ClampAxis(Rotation.Yaw);
	Yaw = static_cast<uint16>(FMath::RoundToInt32(YawDegrees * YawStepsPerDegree) & 0xFFFF);
	PitchHalfDegrees = ToHalfDegrees(Rotation.Pitch);
	RollHalfDegrees = ToHalfDegrees(Rotation.Roll);
	LengthScaleMilli = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt32(GroundTransform.GetScale3D().X * 1000.0), 0, 65535));
}

FTransform FRTSNetLinePiece::MakeGroundTransform(const FVector& LineLocation) const
{
	using namespace RTSNetLinePiecesPrivate;
	const FRotator Rotation(PitchHalfDegrees * 0.5, Yaw / YawStepsPerDegree, RollHalfDegrees * 0.5);
	const FVector Location = LineLocation + FVector(RelativeLocationCm.X, RelativeLocationCm.Y, RelativeLocationCm.Z);
	return FTransform(Rotation, Location, FVector(LengthScaleMilli / 1000.0, 1.0, 1.0));
}

void FRTSNetLinePieceWire::Write(const TArray<FRTSNetLinePiece>& Pieces, const uint8 Header, TArray<uint8>& OutBytes)
{
	using namespace RTSNetLinePiecesPrivate;
	OutBytes.Reset();
	if (FRTSOrderLines::NeedsParts(Pieces))
	{
		FRTSOrderLines::Store(Pieces, Header, OutBytes);
		return;
	}
	const int32 NumPieces = Pieces.Num();
	OutBytes.Reserve(HeaderBytes + NumPieces * BytesPerPiece);
	OutBytes.Add(static_cast<uint8>(NumPieces));
	OutBytes.Add(Header);
	for (int32 Index = 0; Index < NumPieces; ++Index)
	{
		const FRTSNetLinePiece& Piece = Pieces[Index];
		OutBytes.Add(Piece.Type);
		OutBytes.Add(Piece.State);
		AppendUint16(OutBytes, static_cast<uint16>(static_cast<int16>(Piece.RelativeLocationCm.X)));
		AppendUint16(OutBytes, static_cast<uint16>(static_cast<int16>(Piece.RelativeLocationCm.Y)));
		AppendUint16(OutBytes, static_cast<uint16>(static_cast<int16>(Piece.RelativeLocationCm.Z)));
		AppendUint16(OutBytes, Piece.Yaw);
		OutBytes.Add(static_cast<uint8>(Piece.PitchHalfDegrees));
		OutBytes.Add(static_cast<uint8>(Piece.RollHalfDegrees));
		AppendUint16(OutBytes, Piece.LengthScaleMilli);
		AppendUint16(OutBytes, Piece.RiseDeciSeconds);
	}
}

bool FRTSNetLinePieceWire::TryRead(const uint8* Bytes, const int32 NumBytes, TArray<FRTSNetLinePiece>& OutPieces,
                                   uint8& OutHeader)
{
	using namespace RTSNetLinePiecesPrivate;
	OutPieces.Reset();
	OutHeader = 0;
	if (Bytes && NumBytes >= HeaderBytes && Bytes[0] == FRTSOrderLines::Extended)
	{
		return FRTSOrderLines::Load(Bytes, NumBytes, OutPieces, OutHeader);
	}
	if (Bytes == nullptr || NumBytes < HeaderBytes || Bytes[0] > MaxPieces
		|| NumBytes != HeaderBytes + Bytes[0] * BytesPerPiece)
	{
		return false;
	}
	OutHeader = Bytes[1];
	OutPieces.Reserve(Bytes[0]);
	for (int32 Index = 0; Index < Bytes[0]; ++Index)
	{
		const uint8* const At = Bytes + HeaderBytes + Index * BytesPerPiece;
		FRTSNetLinePiece Piece;
		Piece.Type = At[0];
		Piece.State = At[1];
		Piece.RelativeLocationCm = FIntVector(static_cast<int16>(ReadUint16(At + 2)), static_cast<int16>(ReadUint16(At + 4)),
		                                      static_cast<int16>(ReadUint16(At + 6)));
		Piece.Yaw = ReadUint16(At + 8);
		Piece.PitchHalfDegrees = static_cast<int8>(At[10]);
		Piece.RollHalfDegrees = static_cast<int8>(At[11]);
		Piece.LengthScaleMilli = ReadUint16(At + 12);
		Piece.RiseDeciSeconds = ReadUint16(At + 14);
		OutPieces.Add(Piece);
	}
	return true;
}
