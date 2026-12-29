// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevourTypes.h"

#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace PurpleDeathDevourTypes
{
	constexpr uint8 NewsVersion = 1;
	constexpr int32 MaxEntriesInState = 1024;

	void SerializePlace(FArchive& Ar, FVector& Place)
	{
		FVector3f Small(Place);
		Ar << Small;
		Place = FVector(Small);
		if (Ar.IsLoading() && Place.ContainsNaN())
		{
			Ar.SetError();
		}
	}

	void SerializeTime(FArchive& Ar, float& Time)
	{
		Ar << Time;
		if (Ar.IsLoading() && not FMath::IsFinite(Time))
		{
			Ar.SetError();
		}
	}

	template <typename EnumType>
	void SerializeEnum(FArchive& Ar, EnumType& Value)
	{
		uint8 Byte = uint8(Value);
		Ar << Byte;
		if (Byte >= uint8(EnumType::Count))
		{
			Ar.SetError();
			return;
		}
		Value = EnumType(Byte);
	}

	void SerializeAngle(FArchive& Ar, double& Degrees)
	{
		uint8 Byte = FRotator::CompressAxisToByte(Degrees);
		Ar << Byte;
		Degrees = FRotator::NormalizeAxis(FRotator::DecompressAxisFromByte(Byte));
	}

	void SerializeEntry(FArchive& Ar, FPurpleDeathVehicleEntry& Entry, const float Time)
	{
		Ar << Entry.Key << Entry.Address;
		SerializeEnum(Ar, Entry.Clock.Size);
		SerializeEnum(Ar, Entry.Clock.State);
		constexpr float Steps = MAX_uint16;
		uint16 Share = Ar.IsSaving() ? uint16(FMath::RoundToInt(Entry.Clock.GetShare(Time) * Steps)) : 0;
		Ar << Share;
		if (Ar.IsLoading())
		{
			Entry.Clock.ShareThen = Share / Steps;
			Entry.Clock.Since = Time;
		}
	}

	void SerializeEntry(FArchive& Ar, FPurpleDeathTakenEntry& Entry, float)
	{
		Ar << Entry.Key << Entry.Address;
		SerializeEnum(Ar, Entry.Size);
		SerializeTime(Ar, Entry.Time);
		SerializePlace(Ar, Entry.Location);
		SerializeAngle(Ar, Entry.Rotation.Pitch);
		SerializeAngle(Ar, Entry.Rotation.Yaw);
		SerializeAngle(Ar, Entry.Rotation.Roll);
	}

	void SerializeEntry(FArchive& Ar, FPurpleDeathHouseEntry& Entry, float)
	{
		SerializePlace(Ar, Entry.Location);
		Ar << Entry.Direction;
		SerializeTime(Ar, Entry.ClimbTime);
		SerializeTime(Ar, Entry.StopTime);
	}

	void SerializeEntry(FArchive& Ar, FPurpleDeathStrainEntry& Entry, float)
	{
		SerializePlace(Ar, Entry.Location);
		SerializeTime(Ar, Entry.Time);
	}

	template <typename EntryType>
	void SerializeList(FArchive& Ar, TArray<EntryType>& List, const float Time)
	{
		uint16 Num = uint16(FMath::Min(List.Num(), MaxEntriesInState));
		Ar << Num;
		if (Ar.IsError() || Num > MaxEntriesInState)
		{
			Ar.SetError();
			return;
		}
		if (Ar.IsLoading())
		{
			List.SetNum(Num);
		}
		for (int32 Index = 0; Index < Num && not Ar.IsError(); ++Index)
		{
			SerializeEntry(Ar, List[Index], Time);
		}
	}

	template <typename EntryType>
	void MoveSome(TArray<EntryType>& From, TArray<EntryType>& To, int32& InOutRoom)
	{
		const int32 Num = FMath::Min(From.Num(), InOutRoom);
		To.Append(From.GetData(), Num);
		From.RemoveAt(0, Num);
		InOutRoom -= Num;
	}
}

float PurpleDeathDevour::LimitDamage(const float Health, const float MaxHealth, const float Damage, const bool bIsDriving)
{
	constexpr float LastBit = 0.05f;
	return bIsDriving ? Damage : FMath::Clamp(Health - LastBit * MaxHealth, 0.f, Damage);
}

float PurpleDeathDevour::LimitSpineDamage(const float Health, const float MaxHealth, const float Damage, const float ClockShare,
                                          const float StuckFrom)
{
	constexpr bool bIsDriving = false;
	return ClockShare < StuckFrom ? Damage : LimitDamage(Health, MaxHealth, Damage, bIsDriving);
}

float PurpleDeathDevour::GetWeakness(const float WrappedSeconds, const float StandingShare)
{
	constexpr float Steps = 20.f;
	if (WrappedSeconds <= 0.f)
	{
		return 0.f;
	}
	const float Eaten = FMath::Max(WrappedSeconds / EatHouseSeconds, 1.f - StandingShare);
	return FMath::Floor(FMath::Clamp(Eaten, 0.f, 1.f) * Steps) / Steps;
}

float PurpleDeathDevour::GetTurnSpeed(const float ClockShare, const float Slowed)
{
	constexpr float FullSpeed = 1.f;
	return ClockShare < TurnSlowedShare ? FullSpeed : Slowed;
}

bool FPurpleDeathWayOut::Look(const bool bIsOrderedOut, const FVector2D& Place, const float Time)
{
	constexpr float MovedCm = 200.f;
	constexpr float PatienceSeconds = 15.f;
	const bool bHasMoved = not bM_HasPlace || FVector2D::DistSquared(Place, M_Place) >= FMath::Square(MovedCm);
	if (bHasMoved)
	{
		bM_HasPlace = true;
		M_Place = Place;
		M_WaitedSeconds = 0.f;
	}
	else if (bIsOrderedOut && bM_WasOrderedOut)
	{
		M_WaitedSeconds += FMath::Max(Time - M_LastLook, 0.f);
	}
	M_LastLook = Time;
	bM_WasOrderedOut = bIsOrderedOut;
	return bIsOrderedOut && M_WaitedSeconds < PatienceSeconds;
}

float FPurpleDeathVehiclePace::GetStandingSeconds(const EPurpleDeathVehicleSize Size) const
{
	return Size == EPurpleDeathVehicleSize::Heavy ? HeavySeconds
		: Size == EPurpleDeathVehicleSize::Medium ? MediumSeconds : LightSeconds;
}

float FPurpleDeathVehicleClock::GetStandingSeconds(const EPurpleDeathVehicleSize Size)
{
	return FPurpleDeathVehiclePace().GetStandingSeconds(Size);
}

float FPurpleDeathVehicleClock::GetShare(const float Time) const
{
	const float Rate = State == EPurpleDeathVehicleState::Standing ? 1.f
		: State == EPurpleDeathVehicleState::Driving ? Pace.DrivingRate : -Pace.RecoverRate;
	return FMath::Clamp(ShareThen + Rate * FMath::Max(Time - Since, 0.f) / Pace.GetStandingSeconds(Size), 0.f, 1.f);
}

bool FPurpleDeathSteadyState::Look(FPurpleDeathVehicleClock& Clock, const EPurpleDeathVehicleState Seen, const float Time)
{
	constexpr float HoldSeconds = 1.f;
	if (Seen == Clock.State)
	{
		bM_IsWaiting = false;
		return false;
	}
	if (not bM_IsWaiting || Seen != M_Next)
	{
		bM_IsWaiting = true;
		M_Next = Seen;
		M_NextSince = Time;
		return false;
	}
	if (Time - M_NextSince < HoldSeconds)
	{
		return false;
	}
	bM_IsWaiting = false;
	Clock.SetState(Seen, FMath::Max(M_NextSince, Clock.Since));
	return true;
}

bool FPurpleDeathVehicleClock::GetIsHeld(const bool bWasHeld, const float Time) const
{
	constexpr float FreeAfterSeconds = 1.f;
	if (State == EPurpleDeathVehicleState::Free)
	{
		return bWasHeld && Time - Since < FreeAfterSeconds;
	}
	return bWasHeld || GetShare(Time) >= PurpleDeathDevour::CaughtShare;
}

void FPurpleDeathVehicleClock::SetState(const EPurpleDeathVehicleState NewState, const float Time)
{
	ShareThen = GetShare(Time);
	Since = Time;
	State = NewState;
}

float FPurpleDeathClimb::GetFrontZ(const float Seconds) const
{
	const float Climbed = PurpleDeathDevour::ClimbCmPerSecond * FMath::Clamp(Seconds, 0.f, GetWrapSeconds());
	return FootZ + PurpleDeathDevour::ClimbLag * NearCm + Climbed;
}

float FPurpleDeathClimb::GetWrapSeconds() const
{
	using namespace PurpleDeathDevour;
	const float WayCm = FMath::Max(TopZ - FootZ, 0.f) + ClimbLag * (FarCm - NearCm) + ClimbRaggedCm;
	return WayCm / ClimbCmPerSecond;
}

void FPurpleDeathDevourNews::TakeRowFrom(FPurpleDeathDevourNews& Rest)
{
	using namespace PurpleDeathDevourTypes;
	int32 Room = MaxEntriesPerRow;
	MoveSome(Rest.Taken, Taken, Room);
	MoveSome(Rest.Strains, Strains, Room);
	MoveSome(Rest.Vehicles, Vehicles, Room);
	MoveSome(Rest.Houses, Houses, Room);
}

void FPurpleDeathDevourNews::Encode(TArray<uint8>& Out, const float Time) const
{
	Out.Reset();
	FMemoryWriter Writer(Out);
	uint8 Version = PurpleDeathDevourTypes::NewsVersion;
	Writer << Version;
	FPurpleDeathDevourNews Copy = *this;
	Copy.Serialize(Writer, Time);
}

bool FPurpleDeathDevourNews::Decode(const TConstArrayView<uint8> Bytes, const float Time, FPurpleDeathDevourNews& Out)
{
	Out = FPurpleDeathDevourNews();
	FMemoryReaderView Reader(Bytes);
	Reader.ArMaxSerializeSize = Bytes.Num();
	uint8 Version = 0;
	Reader << Version;
	if (Reader.IsError() || Version != PurpleDeathDevourTypes::NewsVersion)
	{
		return false;
	}
	Out.Serialize(Reader, Time);
	return not Reader.IsError() && Reader.AtEnd();
}

void FPurpleDeathDevourNews::Serialize(FArchive& Ar, const float Time)
{
	using namespace PurpleDeathDevourTypes;
	SerializeList(Ar, Vehicles, Time);
	SerializeList(Ar, Taken, Time);
	SerializeList(Ar, Houses, Time);
	SerializeList(Ar, Strains, Time);
}
