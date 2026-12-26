// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathTypes.h"

#include "PurpleDeathOrganism.h"
#include "PurpleDeathTarget.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace PurpleDeathTypes
{
	constexpr uint8 RowVersion = 1;
	constexpr int32 MaxSpinePoints = 64;
	constexpr int32 MaxCutsPerRow = 255;
	// Holes travel in steps of 10 cm: a short for each coordinate reaches 3 km.
	constexpr float CutStepCm = 10.f;
	constexpr float HoldSteps = 10.f;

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
	if (Type == EPurpleDeathOp::Clock)
	{
		return;
	}
	if (Type == EPurpleDeathOp::Cut)
	{
		SerializeCuts(Ar);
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
