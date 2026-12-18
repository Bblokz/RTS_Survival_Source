// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetEventWire.h"

namespace RTSNetEventWirePrivate
{
	constexpr uint8 ExtraSizes[] = {0, 2, 2, 4, 7, 1, 7, 5, 1, 2, 7};
	constexpr uint8 TargetFlag = 128;
	constexpr uint8 DirectionFlag = 64;

	bool ShellBody(FRTSNetEventBytes& Reader, const ERTSNetEventType Type)
	{
		FRTSNetAddress Target;
		Reader.Skip(2);
		if (Type == ERTSNetEventType::ShellImpact)
		{
			const uint8 Result = uint8(Reader.Take()) & 15;
			Reader.Skip(9);
			const uint8 Flags = uint8(Reader.Take());
			return Result <= uint8(ERTSNetShellResult::Faded)
				&& ((Flags & TargetFlag) == 0 || Reader.ReadAddress(Target))
				&& Reader.Skip((Flags & DirectionFlag) ? 4 : 0);
		}
		Reader.Skip(1);
		const uint8 Kind = uint8(Reader.Take()) & 15;
		return Kind < UE_ARRAY_COUNT(ExtraSizes) && Reader.Skip(13)
			&& (Kind != uint8(ERTSNetShellKind::Homing) || Reader.ReadAddress(Target))
			&& Reader.Skip(ExtraSizes[Kind] + 2);
	}

	void Direction(FRTSNetEventBytes& Writer, const FRotator& Value)
	{
		Writer.Put(FRotator::CompressAxisToShort(Value.Yaw), 2);
		Writer.Put(FRotator::CompressAxisToShort(Value.Pitch), 2);
	}

	FRotator Direction(FRTSNetEventBytes& Reader)
	{
		const double Yaw = FRotator::DecompressAxisFromShort(uint16(Reader.Take(2)));
		const double Pitch = FRotator::DecompressAxisFromShort(uint16(Reader.Take(2)));
		return FRotator(Pitch, Yaw, 0).GetNormalized();
	}

	double Fold(const double Axis, const double Other)
	{
		return (1.0 - FMath::Abs(Other)) * (Axis < 0 ? -1 : 1);
	}

	uint8 AxisByte(const double Axis)
	{
		return uint8(FMath::RoundToInt(127.5 * (Axis + 1)));
	}

	void Normal(FRTSNetEventBytes& Writer, const FVector& Value)
	{
		const FVector Unit = Value / FMath::Max(Value.GetAbs().X + Value.GetAbs().Y + Value.GetAbs().Z, UE_DOUBLE_SMALL_NUMBER);
		Writer.Put(AxisByte(Unit.Z < 0 ? Fold(Unit.X, Unit.Y) : Unit.X));
		Writer.Put(AxisByte(Unit.Z < 0 ? Fold(Unit.Y, Unit.X) : Unit.Y));
	}

	FVector Normal(FRTSNetEventBytes& Reader)
	{
		const double First = double(Reader.Take()) / 127.5 - 1;
		const double Second = double(Reader.Take()) / 127.5 - 1;
		const double Height = 1 - FMath::Abs(First) - FMath::Abs(Second);
		return FVector(Height < 0 ? Fold(First, Second) : First,
		               Height < 0 ? Fold(Second, First) : Second, Height).GetSafeNormal();
	}
}

bool FRTSNetEventWire::Launch(const FRTSNetShellLaunch& Data, FRTSNetEvent& Out)
{
	using namespace RTSNetEventWirePrivate;
	const uint8 Kind = uint8(Data.Kind);
	if (Kind >= UE_ARRAY_COUNT(ExtraSizes) || Data.ShellType > 15 || Data.Speed < 0 || Data.Speed > 2 * MAX_uint16)
	{
		return false;
	}
	Out.Type = ERTSNetEventType::ShellLaunch;
	Out.Address = Data.Owner;
	FRTSNetEventBytes Writer(Out);
	Writer.Put(Data.ShotId, 2);
	Writer.Put(Data.Weapon);
	Writer.Put(Kind | (Data.ShellType << 4));
	Writer.Point(Data.Position);
	Direction(Writer, Data.Direction);
	Writer.Put(FMath::RoundToInt(Data.Speed * 0.5), 2);
	if (Data.Kind == ERTSNetShellKind::Homing)
	{
		Writer.Address(Data.Target);
	}
	for (int32 Index = 0; Index < ExtraSizes[Kind]; ++Index)
	{
		Writer.Put(Data.Extra[Index]);
	}
	return Writer.Put(Data.Kind == ERTSNetShellKind::ICBM ? 0 : Data.FlightMs, 2) && Valid(Out);
}

bool FRTSNetEventWire::ReadLaunch(const FRTSNetEvent& Event, FRTSNetShellLaunch& Out)
{
	if (Event.Type != ERTSNetEventType::ShellLaunch || not Valid(Event))
	{
		return false;
	}
	FRTSNetEventBytes Reader(Event.Body, Event.Size);
	Out.Owner = Event.Address;
	Out.ShotId = uint16(Reader.Take(2));
	Out.Weapon = uint8(Reader.Take());
	const uint8 Flags = uint8(Reader.Take());
	Out.Kind = ERTSNetShellKind(Flags & 15);
	Out.ShellType = Flags >> 4;
	Out.Position = Reader.ReadPoint();
	Out.Direction = RTSNetEventWirePrivate::Direction(Reader);
	Out.Speed = 2.0 * double(Reader.Take(2));
	if (Out.Kind == ERTSNetShellKind::Homing)
	{
		Reader.ReadAddress(Out.Target);
	}
	for (int32 Index = 0; Index < RTSNetEventWirePrivate::ExtraSizes[Flags & 15]; ++Index)
	{
		Out.Extra[Index] = uint8(Reader.Take());
	}
	Out.FlightMs = uint16(Reader.Take(2));
	return Reader.Good();
}

bool FRTSNetEventWire::Impact(const FRTSNetShellImpact& Data, FRTSNetEvent& Out)
{
	using namespace RTSNetEventWirePrivate;
	using enum ERTSNetShellResult;
	const bool bContinues = Data.Result == Bounced || Data.Result == PassedWall || Data.Result == OverPenetrated;
	Out.Type = ERTSNetEventType::ShellImpact;
	Out.Address = FRTSNetAddress();
	FRTSNetEventBytes Writer(Out);
	Writer.Put(Data.ShotId, 2);
	Writer.Put(uint8(Data.Result) | (Data.Surface << 4));
	Writer.Point(Data.Position);
	Normal(Writer, Data.Normal);
	Writer.Put(Data.Flags | (Data.Target.Id ? TargetFlag : 0) | (bContinues ? DirectionFlag : 0));
	if (Data.Target.Id)
	{
		Writer.Address(Data.Target);
	}
	if (bContinues)
	{
		Direction(Writer, Data.NewDirection);
	}
	return Writer.Good() && Valid(Out);
}

bool FRTSNetEventWire::ReadImpact(const FRTSNetEvent& Event, FRTSNetShellImpact& Out)
{
	using namespace RTSNetEventWirePrivate;
	if (Event.Type != ERTSNetEventType::ShellImpact || not Valid(Event))
	{
		return false;
	}
	FRTSNetEventBytes Reader(Event.Body, Event.Size);
	Out.ShotId = uint16(Reader.Take(2));
	const uint8 Result = uint8(Reader.Take());
	Out.Result = ERTSNetShellResult(Result & 15);
	Out.Surface = Result >> 4;
	Out.Position = Reader.ReadPoint();
	Out.Normal = Normal(Reader);
	const uint8 Flags = uint8(Reader.Take());
	Out.Flags = Flags & 63;
	Out.Target = FRTSNetAddress();
	if (Flags & TargetFlag)
	{
		Reader.ReadAddress(Out.Target);
	}
	if (Flags & DirectionFlag)
	{
		Out.NewDirection = Direction(Reader);
	}
	return Reader.Good();
}

uint32 FRTSNetEventWire::Aim(const FVector& Offset)
{
	const FRotator Angles = Offset.Rotation();
	const uint32 Distance = uint32(FMath::Min(1023, FMath::RoundToInt(Offset.Size() / 32.0)));
	const uint32 Pitch = uint32(FMath::RoundToInt((Angles.Pitch + 90) * 1023 / 180));
	return ((FRotator::CompressAxisToShort(Angles.Yaw) + 8u) >> 4 & 4095u) | (Pitch << 12) | (Distance << 22);
}

FVector FRTSNetEventWire::AimOffset(const uint32 Packed)
{
	return FRotator(double((Packed >> 12) & 1023) * 180 / 1023 - 90, double(Packed & 4095) * 360 / 4096, 0)
		.Vector() * (double(Packed >> 22) * 32);
}
