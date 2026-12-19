#include "RTSVisionWire.h"

bool FRTSVisionKey::Valid() const
{
	if (not Address)
	{
		return Reveal && Incarnation == Reveal;
	}
	constexpr uint64 KindMask = 3;
	const FRTSNetAddress Identity{Address >> 2, ERTSNetAddressKind(Address & KindMask)};
	return Incarnation && Identity.Id && Identity.IsWellFormed();
}

bool FRTSVisionRow::Valid(const bool bMine) const
{
	if (not Key.Valid() || not Revision || (bRemoved && bEnabled)
		|| (Expiry && (not bEnabled || Expiry <= Effective)))
	{
		return false;
	}
	if (bMine)
	{
		return not Key.Reveal && not Owner && not Radius && Modifier == RTSVision::FullPermille;
	}
	return Owner >= RTSVision::Host && Owner <= RTSVision::Enemy && Radius <= RTSVision::MaxRadius
		&& (not Key.Reveal || Radius) && Modifier > 0 && Modifier <= RTSVision::FullPermille
		&& (not Key.Address || Centre == FIntPoint::ZeroValue);
}

void FRTSVisionRow::Write(FRTSStartWire& Wire, const bool bMine) const
{
	Wire.Put(Key.Address, 8);
	Wire.Put(Key.Incarnation);
	Wire.Put(Revision);
	Wire.Put(Effective, 8);
	Wire.Put(Expiry, 8);
	Wire.Put(bRemoved ? 2 : uint8(bEnabled), 1);
	if (bMine)
	{
		return;
	}
	Wire.Put(Key.Reveal);
	Wire.Put(Owner, 1);
	Wire.Put(Radius);
	Wire.Put(Modifier, 2);
	if (not Key.Address)
	{
		Wire.Put(uint32(Centre.X));
		Wire.Put(uint32(Centre.Y));
	}
}

bool FRTSVisionRow::Read(FRTSStartWire& Wire, const bool bMine, FRTSVisionRow& Out)
{
	FRTSVisionRow Row;
	Row.Key.Address = Wire.Read(8);
	Row.Key.Incarnation = Wire.Number();
	Row.Revision = Wire.Number();
	Row.Effective = Wire.Read(8);
	Row.Expiry = Wire.Read(8);
	const uint8 State = uint8(Wire.Read(1));
	Row.bEnabled = State == 1;
	Row.bRemoved = State == 2;
	if (not bMine)
	{
		Row.Key.Reveal = Wire.Number();
		Row.Owner = uint8(Wire.Read(1));
		Row.Radius = Wire.Number();
		Row.Modifier = uint16(Wire.Read(2));
		if (not Row.Key.Address)
		{
			Row.Centre.X = int32(Wire.Number());
			Row.Centre.Y = int32(Wire.Number());
		}
	}
	if (State > 2 || not Wire.bValid || not Row.Valid(bMine))
	{
		return false;
	}
	Out = Row;
	return true;
}

bool FRTSVisionStream::Apply(const FRTSVisionRow& Row, const uint64 Now)
{
	const auto* Queue = M_Pending.Find(Row.Key);
	const FRTSVisionRow* Previous = Queue ? &Queue->Last() : Current.Find(Row.Key);
	if (Previous && (Previous->Revision >= Row.Revision || Previous->Effective > Row.Effective || Previous->bRemoved))
	{
		return false;
	}
	if (not Previous && Current.Num() + M_Pending.Num() >= RTSVision::MaxRows)
	{
		return false;
	}
	if (Row.Effective > Now)
	{
		if (M_NumPending >= RTSVision::MaxRows)
		{
			return false;
		}
		M_Pending.FindOrAdd(Row.Key).Add(Row);
		++M_NumPending;
		return true;
	}
	if (Queue)
	{
		M_NumPending -= Queue->Num();
		M_Pending.Remove(Row.Key);
	}
	Commit(Row);
	return true;
}

void FRTSVisionStream::Commit(const FRTSVisionRow& Row)
{
	Changed.Add(Row.Key);
	if (Row.bRemoved)
	{
		Reveals.Remove(Row.Key);
		LayoutRevision += Current.Remove(Row.Key);
		return;
	}
	LayoutRevision += uint32(not Current.Contains(Row.Key));
	if (Row.Key.Reveal)
	{
		Reveals.Add(Row.Key);
	}
	Current.Add(Row.Key, Row);
}

void FRTSVisionStream::Advance(const uint64 Now)
{
	for (auto Iterator = M_Pending.CreateIterator(); Iterator; ++Iterator)
	{
		auto& Queue = Iterator.Value();
		int32 Due = 0;
		while (Due < Queue.Num() && Queue[Due].Effective <= Now)
		{
			++Due;
		}
		if (not Due)
		{
			continue;
		}
		Commit(Queue[Due - 1]);
		M_NumPending -= Due;
		Queue.RemoveAt(0, Due, EAllowShrinking::No);
		if (Queue.IsEmpty())
		{
			Iterator.RemoveCurrent();
		}
	}
}

void FRTSVisionStream::Forget(const FRTSVisionKey& Key)
{
	Changed.Remove(Key);
	Reveals.Remove(Key);
	LayoutRevision += Current.Remove(Key);
	if (const auto* Queue = M_Pending.Find(Key))
	{
		M_NumPending -= Queue->Num();
		M_Pending.Remove(Key);
	}
}
