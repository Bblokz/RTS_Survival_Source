#include "RTSVisionResume.h"

bool FRTSVisionResume::Capture(FRTSVisionBindings& Vision, FWrite Write)
{
	FRTSStartWire Body;
	if (not Vision.Snapshot(Body))
	{
		return false;
	}
	for (int32 Offset = 0; Offset < Body.Data.Num(); Offset += Page)
	{
		const int32 Bytes = FMath::Min(Page, Body.Data.Num() - Offset);
		const TArray<uint8> Row(Body.Data.GetData() + Offset, Bytes);
		if (not Write(1 + Offset / Page, Row))
		{
			return false;
		}
	}
	// A paused baseline supersedes every unsent live revision through this cut.
	Vision.M_Deferred = FRTSStartWire();
	Vision.M_Changes.Dirty.Reset();
	Vision.M_Private.Dirty.Reset();
	return true;
}

void FRTSVisionResume::Start()
{
	M_Image = FRTSStartWire();
	M_Observed.Reset();
}

bool FRTSVisionResume::Apply(const uint64 Key, const TArray<uint8>& Row)
{
	const int32 Offset = M_Image.Data.Num();
	if (Offset % Page || Key != uint64(1 + Offset / Page) || Row.IsEmpty()
		|| Row.Num() > Page || Row.Num() > Limit - Offset)
	{
		return false;
	}
	M_Image.Data.Append(Row);
	return true;
}

bool FRTSVisionResume::Resolve(FRTSVisionBindings& Vision, UWorld& World, const uint64 FrozenMs)
{
	FRTSStartWire Actual;
	M_Image.Cursor = 0;
	if (not Vision.Restore(World, M_Image, FrozenMs) || not Vision.EncodeState(Actual))
	{
#if RTS_WITH_MAP_TESTS
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE vision refused step=restore cursor=%d size=%d"),
			M_Image.Cursor, M_Image.Data.Num());
#endif
		return false;
	}
	M_Observed = MoveTemp(Actual.Data);
#if RTS_WITH_MAP_TESTS
	if (M_Observed != M_Image.Data)
	{
		int32 First = 0;
		while (First < M_Observed.Num() && First < M_Image.Data.Num() && M_Observed[First] == M_Image.Data[First])
		{
			++First;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE vision refused step=readback host=%d guest=%d first=%d"),
			M_Image.Data.Num(), M_Observed.Num(), First);
	}
#endif
	return M_Observed == M_Image.Data;
}

bool FRTSVisionResume::Observe(const uint64 Key, TArray<uint8>& Out) const
{
	if (not Key || Key > uint64(1 + Limit / Page))
	{
		return false;
	}
	const int32 Offset = (int32(Key) - 1) * Page;
	if (not M_Observed.IsValidIndex(Offset))
	{
		return false;
	}
	Out.Reset();
	Out.Append(M_Observed.GetData() + Offset, FMath::Min(Page, M_Observed.Num() - Offset));
	return true;
}
