#include "RTSOwnerWire.h"

bool FOwnerKey::operator<(const FOwnerKey& Other) const
{
	if (Field != Other.Field)
	{
		return Field < Other.Field;
	}
	if (Address != Other.Address)
	{
		return Address < Other.Address;
	}
	return Id == Other.Id ? Sub < Other.Sub : Id < Other.Id;
}

uint64 FOwnerTimer::Deadline() const
{
	if (bHeld || not Rate || Elapsed > Duration)
	{
		return 0;
	}
	const uint64 Remaining = uint64(Duration - Elapsed) * RTSOwnerWire::Unity;
	return Start + (Remaining + Rate - 1) / Rate;
}

bool FOwnerTimer::Valid() const
{
	return Duration && Revision && Rate && Elapsed <= Duration && Deadline() == End
		&& (bHeld || End >= Start);
}

uint32 FOwnerTimer::Display(const uint64 Simulation) const
{
	if (bHeld || Simulation <= Start)
	{
		return Elapsed;
	}
	if (Simulation >= End)
	{
		return Duration;
	}
	return Elapsed + uint32((Simulation - Start) * Rate / RTSOwnerWire::Unity);
}

void RTSOwnerWire::WriteChange(FRTSStartWire& Wire, const FOwnerKey& Key, const FOwnerValue* Value)
{
#if PLATFORM_LITTLE_ENDIAN
	// The common fixed row has no timer. Reserve once and copy the individual
	// fields without struct padding, preserving the canonical byte sequence.
	if (Value && not Value->Timer.Duration)
	{
		constexpr int32 RowBytes = 46;
		const int32 Offset = Wire.Data.AddUninitialized(RowBytes);
		uint8* Cursor = Wire.Data.GetData() + Offset;
		const auto Put = [&Cursor](const auto Number)
		{
			FMemory::Memcpy(Cursor, &Number, sizeof(Number));
			Cursor += sizeof(Number);
		};
		Put(uint8(Key.Field));
		Put(uint64(Key.Address));
		Put(uint32(Key.Id));
		Put(uint32(Key.Sub));
		Put(uint8(1));
		Put(uint32(Value->Amount));
		Put(uint32(Value->Capacity));
		Put(uint32(Value->Reserved));
		Put(uint32(Value->Income));
		Put(uint32(Value->Drain));
		Put(uint64(Value->Target));
		check(Cursor == Wire.Data.GetData() + Offset + RowBytes);
		return;
	}
#endif
	Wire.Put(uint8(Key.Field), 1);
	Wire.Put(Key.Address, 8);
	Wire.Put(Key.Id);
	Wire.Put(Key.Sub);
	Wire.Put(Value ? (Value->Timer.Duration ? 2 : 1) : 0, 1);
	if (not Value)
	{
		return;
	}
	Wire.Put(uint32(Value->Amount));
	Wire.Put(uint32(Value->Capacity));
	Wire.Put(uint32(Value->Reserved));
	Wire.Put(uint32(Value->Income));
	Wire.Put(uint32(Value->Drain));
	Wire.Put(Value->Target, 8);
	const auto& Timer = Value->Timer;
	if (Timer.Duration)
	{
		Wire.bValid &= Timer.Valid();
		Wire.Put(Timer.Start, 8);
		Wire.Put(Timer.Duration);
		Wire.Put(Timer.Elapsed);
		Wire.Put(Timer.Rate);
		Wire.Put(Timer.bHeld, 1);
		Wire.Put(Timer.Revision);
		Wire.Put(Timer.End, 8);
	}
}

bool RTSOwnerWire::ReadChange(FRTSStartWire& Wire, FOwnerKey& Key, TOptional<FOwnerValue>& Value)
{
	Key.Field = EOwnerField(Wire.Read(1));
	Key.Address = Wire.Read(8);
	Key.Id = Wire.Number();
	Key.Sub = Wire.Number();
	const uint8 Mode = uint8(Wire.Read(1));
	if (not Wire.bValid || Key.Field < EOwnerField::Resource || Key.Field > EOwnerField::OrderPose || Mode > 2)
	{
		return false;
	}
	Value.Reset();
	if (not Mode)
	{
		return true;
	}
	FOwnerValue& Row = Value.Emplace();
	Row.Amount = int32(Wire.Number());
	Row.Capacity = int32(Wire.Number());
	Row.Reserved = int32(Wire.Number());
	Row.Income = int32(Wire.Number());
	Row.Drain = int32(Wire.Number());
	Row.Target = Wire.Read(8);
	if (Mode == 1)
	{
		return Wire.bValid;
	}
	auto& Timer = Row.Timer;
	Timer.Start = Wire.Read(8);
	Timer.Duration = Wire.Number();
	Timer.Elapsed = Wire.Number();
	Timer.Rate = Wire.Number();
	const uint8 Held = uint8(Wire.Read(1));
	Timer.bHeld = Held != 0;
	Timer.Revision = Wire.Number();
	Timer.End = Wire.Read(8);
	return Wire.bValid && Held <= 1 && Timer.Valid();
}

FString FOwnerFrame::Digest() const
{
	TArray<FOwnerKey> Order;
	Values.GenerateKeyArray(Order);
	Order.Sort();
	return DigestOrdered(Order);
}

FString FOwnerFrame::DigestOrdered(const TArray<FOwnerKey>& Order) const
{
	if (Order.Num() != Values.Num())
	{
		return {};
	}
	FRTSStartWire Wire;
	constexpr int32 FixedRowBytes = 46;
	Wire.Data.Reserve(Order.Num() * FixedRowBytes + 17);
	Wire.Put(FRTSMatchSlots::Guest, 1);
	Wire.Put(Revision);
	Wire.Put(Stamp, 8);
	Wire.Put(Order.Num());
	for (const auto& Key : Order)
	{
		const auto* Value = Values.Find(Key);
		if (not Value)
		{
			return {};
		}
		RTSOwnerWire::WriteChange(Wire, Key, Value);
	}
	return Wire.Digest();
}

bool FOwnerFrame::Changed(const FOwnerFrame& Previous, const bool bIncomeDue, const TSet<FOwnerKey>* Changes) const
{
	if (Previous.Values.Num() != Values.Num())
	{
		return true;
	}
	const auto Due = [&Previous, bIncomeDue](const FOwnerKey& Key, const FOwnerValue* Value)
	{
		const auto* Old = Previous.Values.Find(Key);
		if (not Value || not Old)
		{
			return Old != Value;
		}
		if (*Value == *Old)
		{
			return false;
		}
		FOwnerValue Copy = *Value;
		Copy.Amount = Old->Amount;
		return bIncomeDue || Key.Field != EOwnerField::Resource || Value->Amount < Old->Amount || Copy != *Old;
	};
	if (Changes)
	{
		for (const auto& Key : *Changes)
		{
			if (Due(Key, Values.Find(Key)))
			{
				return true;
			}
		}
		return false;
	}
	for (const auto& Pair : Values)
	{
		if (Due(Pair.Key, &Pair.Value))
		{
			return true;
		}
	}
	return false;
}

FOwnerPacket FOwnerNotice::Encode() const
{
	FOwnerPacket Packet;
	Packet.Kind = RTSOwnerWire::Notice;
	auto& Body = Packet.Body;
	Body.Put(Id);
	Body.Put(Category, 1);
	Body.Put(LocalizedKey, 2);
	Body.Put(uint32(First));
	Body.Put(uint32(Second));
	Body.Put(Address, 8);
	Body.Put(Expiry, 8);
	return Packet;
}

bool FOwnerNotice::Decode(FRTSStartWire& Body)
{
	Id = Body.Number();
	Category = uint8(Body.Read(1));
	LocalizedKey = uint16(Body.Read(2));
	First = int32(Body.Number());
	Second = int32(Body.Number());
	Address = Body.Read(8);
	Expiry = Body.Read(8);
	return Id && Category && LocalizedKey && Expiry && Body.Complete();
}
