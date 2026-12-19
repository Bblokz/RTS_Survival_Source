#include "RTSVisionBindings.h"
#include "Engine/World.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

bool FRTSVisionBindings::Accept(const ERTSControl Kind, const bool bReliable, const bool bHost)
{
	return not bHost && bReliable && (Kind == RTSVision::Change || Kind == RTSVision::Mine);
}

bool FRTSVisionBindings::FFeed::Update(FRTSVisionRow Row, const uint64 Now)
{
	if (const FRTSVisionRow* Previous = Latest.Find(Row.Key))
	{
		Row.Revision = Previous->Revision;
		Row.Effective = Previous->Effective;
		if (Row == *Previous)
		{
			return true;
		}
	}
	else if (Latest.Num() >= RTSVision::MaxRows)
	{
		return false;
	}
	++Row.Revision;
	Row.Effective = Now;
	if (not Row.Valid(not Row.Owner))
	{
		return false;
	}
	Latest.Add(Row.Key, Row);
	Dirty.Add(Row.Key);
	return true;
}

void FRTSVisionBindings::FFeed::Remove(const FRTSVisionKey Key, const uint64 Now)
{
	FRTSVisionRow* const Row = Latest.Find(Key);
	if (not Row || Row->bRemoved)
	{
		return;
	}
	Row->bRemoved = true;
	Row->bEnabled = false;
	Row->Effective = Now;
	Row->Expiry = 0;
	++Row->Revision;
	Dirty.Add(Key);
}

void FRTSVisionBindings::Publish(FRTSVisionRow Row, const bool bMine)
{
	if (Row.Expiry && Row.Expiry <= M_Now)
	{
		Row.bEnabled = false;
		Row.Expiry = 0;
	}
	FFeed& Feed = bMine ? M_Private : M_Changes;
	bM_Failed |= not Feed.Update(Row, M_Now);
}

bool FRTSVisionBindings::FFeed::Pack(FRTSStartWire& Body)
{
	if (Dirty.IsEmpty())
	{
		return false;
	}
	constexpr int32 MaxRowBytes = 52;
	constexpr int32 Limit = (FRTSControlPacket::MaxPayload - 1) / MaxRowBytes;
	const int32 Count = FMath::Min(Dirty.Num(), Limit);
	Body.Put(Count, 1);
	auto Iterator = Dirty.CreateIterator();
	for (int32 Index = 0; Index < Count; ++Index, ++Iterator)
	{
		const FRTSVisionKey Key = *Iterator;
		const FRTSVisionRow Row = Latest.FindChecked(Key);
		Row.Write(Body, not Row.Owner);
		if (Row.bRemoved)
		{
			Latest.Remove(Key);
		}
		Iterator.RemoveCurrent();
	}
	return true;
}

uint64 FRTSVisionBindings::DrawTime(const uint64 AnchorMs, const uint32 MovementMs, const uint32 RateMilli,
	const double DrawSeconds)
{
	constexpr double Thousand = 1000;
	const double DifferenceMs = DrawSeconds * Thousand - MovementMs;
	const double Simulation = double(AnchorMs) + DifferenceMs * RateMilli / Thousand;
	return Simulation > 0 && FMath::IsFinite(Simulation) ? uint64(Simulation) : 0;
}

void FRTSVisionBindings::Pump(TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send)
{
	if (not Host() || bM_Failed)
	{
		return;
	}
	if (M_Deferred.Data.IsEmpty() && not Take(M_Kind, M_Deferred))
	{
		return;
	}
	if (Send(M_Kind, M_Deferred))
	{
		M_Deferred = FRTSStartWire();
	}
}

bool FRTSVisionBindings::Take(ERTSControl& Kind, FRTSStartWire& Body)
{
	if (not Host() || bM_Failed || not Body.Data.IsEmpty())
	{
		return false;
	}
	Kind = RTSVision::Mine;
	if (M_Private.Pack(Body))
	{
		return true;
	}
	Kind = RTSVision::Change;
	return M_Changes.Pack(Body);
}

bool FRTSVisionBindings::Receive(const ERTSControl Kind, FRTSStartWire& Body)
{
	constexpr int32 MaxBatch = 14;
	const int32 Count = int32(Body.Read(1));
	if (not Accept(Kind, true, Host()) || Count < 1 || Count > MaxBatch)
	{
		return false;
	}
	const bool bMine = Kind == RTSVision::Mine;
	FRTSVisionStream& Stream = bMine ? M_Known : M_Remote;
	TArray<FRTSVisionRow, TInlineAllocator<MaxBatch>> Rows;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FRTSVisionRow Row;
		if (not FRTSVisionRow::Read(Body, bMine, Row) || Rows.ContainsByPredicate(
			[&Row](const FRTSVisionRow& Other) { return Other.Key == Row.Key; }))
		{
			return false;
		}
		Rows.Add(Row);
	}
	if (not Body.Complete())
	{
		return false;
	}
	for (const FRTSVisionRow& Row : Rows)
	{
		if (not Stream.Apply(Row, M_Now))
		{
			bM_Failed = true;
			return false;
		}
	}
	return true;
}

void FRTSVisionBindings::ResetConnection()
{
	M_Deferred = FRTSStartWire();
	M_Actors.Reset();
	bM_NeedsSync = true;
	M_Remote = FRTSVisionStream();
	M_Known = FRTSVisionStream();
	M_Changes = FFeed();
	M_Private = FFeed();
	for (auto& Pair : M_Entries)
	{
		Pair.Value.Key = FRTSVisionKey();
		Pair.Value.bSampled = false;
		Pair.Value.bDirty = true;
		Pair.Value.bNeedsView = true;
		Pair.Value.Cached = FRTSVisionSource();
		Pair.Value.bShown = false;
		Pair.Value.bCheckedVisibility = false;
		Pair.Value.Published = FRTSVisionRow();
	}
	M_Sources.Reset();
	M_SourceKeys.Reset();
	bM_Picture = false;
	bM_Failed = false;
}

namespace RTSVision
{
	void Geometry(FRTSStartWire& Body, const FVector2D Centre, const float Extent)
	{
		Body.Put(uint32(FMath::RoundToInt(Centre.X)));
		Body.Put(uint32(FMath::RoundToInt(Centre.Y)));
		Body.Put(uint32(FMath::RoundToInt(Extent)));
		Body.Put(Side, 2);
	}

	bool ReadBaseline(FRTSStartWire& Body, const bool bMine, FRTSVisionStream& Stream, const uint64 Frozen)
	{
		const uint32 Count = Body.Number();
		if (Count > MaxRows || not Body.bValid)
		{
			return false;
		}
		uint64 LastAddress = 0;
		uint32 LastReveal = 0;
		for (uint32 Index = 0; Index < Count; ++Index)
		{
			FRTSVisionRow Row;
			if (not FRTSVisionRow::Read(Body, bMine, Row) || Row.bRemoved || Row.Effective > Frozen
				|| (Row.Expiry && Row.Expiry <= Frozen) || Row.Key.Address < LastAddress
				|| (Row.Key.Address == LastAddress && Row.Key.Reveal <= LastReveal)
				|| not Stream.Apply(Row, Frozen))
			{
				return false;
			}
			LastAddress = Row.Key.Address;
			LastReveal = Row.Key.Reveal;
		}
		return true;
	}
}

bool FRTSVisionBindings::Snapshot(FRTSStartWire& Body) const
{
	return Host() && EncodeState(Body);
}

bool FRTSVisionBindings::EncodeState(FRTSStartWire& Body) const
{
	if (not bM_Picture || bM_Failed || M_Exploration.Num() != RTSVision::HistoryBytes)
	{
		return false;
	}
	RTSVision::Geometry(Body, M_Centre, M_Extent);
	Body.Data.Append(M_Exploration);
	const auto WriteFeed = [&Body](const TMap<FRTSVisionKey, FRTSVisionRow>& Feed, const bool bMine)
	{
		TArray<FRTSVisionRow> Rows;
		for (const auto& Pair : Feed)
		{
			if (not Pair.Value.bRemoved)
			{
				Rows.Add(Pair.Value);
			}
		}
		Rows.Sort([](const FRTSVisionRow& Left, const FRTSVisionRow& Right)
		{
			return Left.Key.Address == Right.Key.Address ? Left.Key.Reveal < Right.Key.Reveal :
				Left.Key.Address < Right.Key.Address;
		});
		Body.Put(Rows.Num());
		for (const auto& Row : Rows)
		{
			Row.Write(Body, bMine);
		}
	};
	WriteFeed(Host() ? M_Changes.Latest : M_Remote.Current, false);
	WriteFeed(Host() ? M_Private.Latest : M_Known.Current, true);
	return true;
}

bool FRTSVisionBindings::Restore(UWorld& World, FRTSStartWire& Body, const uint64 FrozenMs)
{
	AFowManager* const Manager = FRTS_Statics::GetFowManager(&World);
	if (Host() || Find(&World) != this || not IsValid(Manager) || not Fit(*Manager))
	{
		return false;
	}
	bM_Picture = false;
	if (not ReadSnapshot(Body, FrozenMs))
	{
		return false;
	}
	bM_Restoring = true;
	Refresh(World, FrozenMs);
	bM_Restoring = false;
	return bM_Picture && not bM_Failed;
}

bool FRTSVisionBindings::ReadSnapshot(FRTSStartWire& Body, const uint64 FrozenMs)
{
	FRTSStartWire Expected;
	RTSVision::Geometry(Expected, M_Centre, M_Extent);
	for (const uint8 Byte : Expected.Data)
	{
		if (Body.Read(1) != Byte)
		{
			return false;
		}
	}
	TArray<uint8> History;
	for (int32 Index = 0; Index < RTSVision::HistoryBytes; ++Index)
	{
		History.Add(uint8(Body.Read(1)));
	}
	FRTSVisionStream Sources, Knowledge;
	if (not RTSVision::ReadBaseline(Body, false, Sources, FrozenMs)
		|| not RTSVision::ReadBaseline(Body, true, Knowledge, FrozenMs) || not Body.Complete())
	{
		return false;
	}
	for (const auto& Pair : Knowledge.Current)
	{
		if (not Sources.Current.Contains(Pair.Key))
		{
			return false;
		}
	}
	bM_NeedsSync = true;
	M_Remote = MoveTemp(Sources);
	M_Known = MoveTemp(Knowledge);
	M_Exploration = MoveTemp(History);
	M_HistoryUpload.Reset();
	M_Now = FrozenMs;
	bM_HistoryDirty = true;
	return true;
}
