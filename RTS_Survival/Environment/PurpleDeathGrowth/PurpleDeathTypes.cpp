// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathTypes.h"

#include "PurpleDeathOrganism.h"
#include "PurpleDeathTarget.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace PurpleDeathTypes
{
	constexpr uint8 RowVersion = 3;
	constexpr int32 MaxSpinePoints = 64;
	constexpr int32 MaxCutsPerRow = 255;
	constexpr uint16 MaxPayload = 1024;
	// Holes travel in steps of 10 cm: a short for each coordinate reaches 3 km.
	constexpr float CutStepCm = 10.f;
	constexpr float HoldSteps = 10.f;

	// Ten centimetres across and one up; a spine stands within three kilometres of the middle of the map.
	void SerializePlace(FArchive& Ar, FVector& Location)
	{
		const auto ToShort = [](const double Value)
		{
			return int16(FMath::Clamp(FMath::RoundToInt(Value), MIN_int16, MAX_int16));
		};
		int16 X = ToShort(Location.X / CutStepCm);
		int16 Y = ToShort(Location.Y / CutStepCm);
		int16 Z = ToShort(Location.Z);
		Ar << X << Y << Z;
		Location = FVector(X * CutStepCm, Y * CutStepCm, Z);
	}

	void SerializeSpine(FArchive& Ar, TArray<FVector>& Spine)
	{
		uint8 NumPoints = uint8(FMath::Min(Spine.Num(), MaxSpinePoints));
		Ar << NumPoints;
		if (Ar.IsLoading())
		{
			if (NumPoints > MaxSpinePoints)
			{
				Ar.SetError();
				return;
			}
			Spine.SetNumZeroed(NumPoints);
		}
		for (int32 Point = 0; Point < NumPoints; ++Point)
		{
			FVector3f Small(Spine[Point]);
			Ar << Small;
			Spine[Point] = FVector(Small);
		}
	}
}

void FPurpleDeathOp::Encode(TArray<uint8>& OutRow)
{
	OutRow.Reset();
	FMemoryWriter Writer(OutRow);
	uint8 Version = PurpleDeathTypes::RowVersion;
	Writer << Version;
	Serialize(Writer);
}

bool FPurpleDeathOp::Decode(const TConstArrayView<uint8> Row, FPurpleDeathOp& OutOp)
{
	OutOp = FPurpleDeathOp();
	FMemoryReaderView Reader(Row);
	Reader.ArMaxSerializeSize = Row.Num();
	uint8 Version = 0;
	Reader << Version;
	if (Reader.IsError() || Version != PurpleDeathTypes::RowVersion)
	{
		return false;
	}
	OutOp.Serialize(Reader);
	const bool bIsSane = OutOp.Type > EPurpleDeathOp::None && OutOp.Type < EPurpleDeathOp::Count &&
		FMath::IsFinite(OutOp.Time) && not OutOp.Location.ContainsNaN() && FMath::IsFinite(OutOp.ReachCm) &&
		FMath::IsFinite(OutOp.SpeedCmPerSecond) && FMath::IsFinite(OutOp.SurgeCapCm);
	return bIsSane && not Reader.IsError() && Reader.AtEnd();
}

void FPurpleDeathOp::Serialize(FArchive& Ar)
{
	Ar << reinterpret_cast<uint8&>(Type) << Time;
	if (SerializeWithoutId(Ar))
	{
		return;
	}
	FString IdText = Id.ToString();
	Ar << IdText;
	Id = FName(*IdText);
	switch (Type)
	{
	case EPurpleDeathOp::Warn:
		Ar << Location << Seconds;
		break;
	case EPurpleDeathOp::OpenNest:
	case EPurpleDeathOp::OpenHeart:
		Ar << Location << ReachCm << SpeedCmPerSecond << SurgeStepCm << SurgeCapCm << Seconds;
		break;
	case EPurpleDeathOp::OpenArtery:
		Ar << Location;
		PurpleDeathTypes::SerializeSpine(Ar, Spine);
		break;
	case EPurpleDeathOp::Vulnerable:
		Ar << bIsVulnerable;
		break;
	case EPurpleDeathOp::Surge:
		Ar << ReachCm;
		break;
	default:
		break;
	}
}

bool FPurpleDeathOp::SerializeWithoutId(FArchive& Ar)
{
	switch (Type)
	{
	case EPurpleDeathOp::Clock:
		return true;
	case EPurpleDeathOp::Cut:
		SerializeCuts(Ar);
		return true;
	case EPurpleDeathOp::SpineGrow:
		Thorn.SerializeGrow(Ar);
		PurpleDeathTypes::SerializePlace(Ar, Location);
		return true;
	case EPurpleDeathOp::SpineAttack:
		Thorn.SerializeAttack(Ar);
		return true;
	case EPurpleDeathOp::SpineDie:
		Thorn.SerializeDie(Ar);
		return true;
	case EPurpleDeathOp::SpineHit:
		Ar << Thorn.Id;
		return true;
	case EPurpleDeathOp::Danger:
		Ar << bIsDangerous;
		return true;
	case EPurpleDeathOp::Reopen:
		Ar << Location << ReachCm;
		return true;
	case EPurpleDeathOp::Devour:
		SerializePayload(Ar);
		return true;
	default:
		return false;
	}
}

void FPurpleDeathOp::SerializePayload(FArchive& Ar)
{
	uint16 Num = uint16(FMath::Min<int32>(Payload.Num(), PurpleDeathTypes::MaxPayload));
	Ar << Num;
	if (Num > PurpleDeathTypes::MaxPayload)
	{
		Ar.SetError();
		return;
	}
	Payload.SetNumZeroed(Num);
	Ar.Serialize(Payload.GetData(), Num);
}

void FPurpleDeathOp::SerializeCuts(FArchive& Ar)
{
	using namespace PurpleDeathTypes;
	uint8 NumCuts = uint8(FMath::Min(Cuts.Num(), MaxCutsPerRow));
	Ar << NumCuts;
	if (Ar.IsLoading())
	{
		Cuts.SetNum(NumCuts);
	}
	for (int32 Index = 0; Index < NumCuts; ++Index)
	{
		FPurpleDeathCut& Hole = Cuts[Index];
		const auto ToShort = [](const double Value)
		{
			return int16(FMath::Clamp(FMath::RoundToInt(Value / CutStepCm), MIN_int16, MAX_int16));
		};
		int16 X = ToShort(Hole.Location.X);
		int16 Y = ToShort(Hole.Location.Y);
		uint8 Radius = uint8(FMath::Clamp(FMath::RoundToInt(Hole.RadiusCm / CutStepCm), 0, MAX_uint8));
		uint8 Hold = uint8(FMath::Clamp(FMath::RoundToInt(Hole.HoldSeconds * HoldSteps), 0, MAX_uint8));
		Ar << X << Y << Radius << Hold;
		Hole.Location = FVector2D(X, Y) * CutStepCm;
		Hole.RadiusCm = Radius * CutStepCm;
		Hole.HoldSeconds = Hold / HoldSteps;
	}
}

void FPurpleDeathBody::Serialize(FArchive& Ar)
{
	FString IdText = Id.ToString();
	Ar << IdText << reinterpret_cast<uint8&>(Kind) << Location;
	Id = FName(*IdText);
	PurpleDeathTypes::SerializeSpine(Ar, Spine);
	Ar << Source << WarnTime << WarnSeconds << OpenTime << ShellTime << DeathTime << bIsVulnerable;
	Ar << ReachCm << SurgeStepCm << SurgeCapCm << SurgeSeconds << NextSurgeTime << NumSurges;
}
