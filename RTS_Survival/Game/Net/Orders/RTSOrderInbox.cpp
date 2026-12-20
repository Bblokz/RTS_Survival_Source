#include "RTSOrderInbox.h"

uint16 FRTSOrderQuota::Charge(const double Now, const int32 Size, const bool bFirst)
{
	const double Elapsed = FMath::Max(0., Now - Last);
	Last = FMath::Max(Last, Now);
	Orders = FMath::Min(OrdersPerSecond * BurstSeconds, Orders + OrdersPerSecond * Elapsed);
	Bytes = FMath::Min(BytesPerSecond * BurstSeconds, Bytes + BytesPerSecond * Elapsed);
	const double Cost = Size + RTSOrders::FrameBytes;
	const double Wait = FMath::Max((Cost - Bytes) / BytesPerSecond, (double(bFirst) - Orders) / OrdersPerSecond);
	Bytes = FMath::Max(0., Bytes - Cost);
	if (bFirst && Orders >= 1)
	{
		--Orders;
	}
	constexpr double Milliseconds = 1000;
	return Wait > 0 ? uint16(FMath::CeilToInt(Wait * Milliseconds)) : 0;
}

bool FRTSOrderInbox::Malformed()
{
	constexpr int32 CloseThreshold = 3;
	++M_Strikes;
	UE_LOG(LogTemp, Warning, TEXT("RTS_ORDER malformed strikes=%d received=%u processed=%u assembling=%u bytes=%d of %u"),
		int32(M_Strikes), M_Received, M_Processed, M_Current.Id, M_Current.Bytes.Num(), M_Current.Total);
	return M_Strikes < CloseThreshold;
}

bool FRTSOrderInbox::Receive(FRTSStartWire Wire, const double Now, FRTSOrderReceipt& Answer, const bool bPaused)
{
	using namespace RTSOrders;
	Answer = FRTSOrderReceipt();
	const uint32 Id = Wire.Number();
	const int32 Index = int32(Wire.Read(2));
	const int32 Count = int32(Wire.Read(2));
	const uint32 Total = Wire.Number();
	const uint16 Retry = M_Quota.Charge(Now, Wire.Data.Num(), Index == 0);
	if (not Wire.bValid || not Id || Id > LastId || not Total || Total > MaxBytes
		|| Count != FMath::DivideAndRoundUp(int32(Total), Slice) || Index >= Count
		|| Wire.Data.Num() != PartHeader + FMath::Min(Slice, int32(Total) - Index * Slice))
	{
		return Malformed();
	}
	if (Expire(Now, Answer))
	{
		return Malformed();
	}
	const uint8* const Hash = Wire.Data.GetData() + Wire.Cursor;
	if (not M_Current.Id && Index == 0)
	{
		M_Current.Id = Id;
		M_Current.Total = Total;
		M_Current.Deadline = Now + Timeout;
		M_Current.Digest.Append(Hash, DigestBytes);
	}
	if (M_Current.Id != Id || M_Current.Total != Total || M_Current.Bytes.Num() != Index * Slice
		|| FMemory::Memcmp(Hash, M_Current.Digest.GetData(), DigestBytes))
	{
		return Malformed();
	}
	M_Current.bPaused |= bPaused;
	M_Current.Retry = FMath::Max(M_Current.Retry, Retry);
	M_Current.Bytes.Append(Wire.Data.GetData() + PartHeader, Wire.Data.Num() - PartHeader);
	return Index + 1 < Count || Complete(Answer);
}

bool FRTSOrderInbox::Expire(const double Now, FRTSOrderReceipt& Answer)
{
	if (not M_Current.Id || Now < M_Current.Deadline)
	{
		return false;
	}
	Answer = FRTSOrderReceipt();
	Answer.Id = M_Current.Id;
	Answer.Reason = ERTSOrderReason::Expired;
	if (Answer.Id == M_Received + 1)
	{
		++M_Received;
		Record(M_Current.Digest, Answer);
	}
	M_Current = FAssembly();
	return true;
}

bool FRTSOrderInbox::Replay(const FAssembly& Request, FRTSOrderReceipt& Answer)
{
	const auto* const Cached = M_Cache.Find(Request.Id);
	const auto* const Pending = M_Pending.FindByPredicate([&Request](const FRTSOrderWork& Work)
	{
		return Work.Id == Request.Id;
	});
	if ((Cached && Cached->Digest != Request.Digest) || (Pending && Pending->Digest != Request.Digest))
	{
		Answer.Id = Request.Id;
		Answer.Reason = ERTSOrderReason::Conflict;
		return Malformed();
	}
	if (Cached)
	{
		Answer = Cached->Receipt;
	}
	else if (not Pending)
	{
		Answer.Id = Request.Id;
		Answer.Reason = ERTSOrderReason::Expired;
	}
	return true;
}

bool FRTSOrderInbox::Complete(FRTSOrderReceipt& Answer)
{
	FAssembly Request = MoveTemp(M_Current);
	M_Current = FAssembly();
	if (FRTSOrderCodec::Digest(Request.Bytes) != Request.Digest)
	{
		return Malformed();
	}
	if (Request.Id <= M_Received)
	{
		return Replay(Request, Answer);
	}
	Answer.Id = Request.Id;
	if (M_Received - M_Processed >= History)
	{
		return false;
	}
	if (Request.Id != M_Received + 1)
	{
		Answer.Reason = ERTSOrderReason::Gap;
		return Malformed();
	}
	++M_Received;
	FRTSOrderWork Work;
	if (Request.Retry)
	{
		Answer.Reason = ERTSOrderReason::RateLimited;
		Answer.RetryMs = Request.Retry;
	}
	else if (Request.bPaused)
	{
		Answer.Reason = ERTSOrderReason::Paused;
	}
	else if (M_Pending.Num() >= RTSOrders::MaxPending)
	{
		Answer.Reason = ERTSOrderReason::Busy;
	}
	else if (not FRTSOrderCodec::Decode(Request.Bytes, Work.Intent))
	{
		Answer.Reason = ERTSOrderReason::Invalid;
	}
	else
	{
		Work.Result.Id = Work.Id = Request.Id;
		Work.Digest = MoveTemp(Request.Digest);
		M_Pending.Add(MoveTemp(Work));
		Answer.Id = 0;
		return true;
	}
	Record(Request.Digest, Answer);
	return Answer.Reason != ERTSOrderReason::Invalid || Malformed();
}

void FRTSOrderInbox::Record(const TArray<uint8>& Digest, const FRTSOrderReceipt& Answer)
{
	M_Cache.Add(Answer.Id, FCached{Digest, Answer});
	if (Answer.Id > History)
	{
		M_Cache.Remove(Answer.Id - History);
	}
	while (M_Processed < M_Received && M_Cache.Contains(M_Processed + 1))
	{
		++M_Processed;
	}
}

void FRTSOrderInbox::Drain(TFunctionRef<void(FRTSOrderWork&)> Execute,
	TFunctionRef<void(const FRTSOrderReceipt&)> Deliver)
{
	if (bM_Draining)
	{
		return;
	}
	TGuardValue<bool> Guard(bM_Draining, true);
	const int32 Count = M_Pending.Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FRTSOrderWork Work = M_Pending[Index];
		Execute(Work);
		Record(Work.Digest, Work.Result);
		Deliver(Work.Result);
	}
	M_Pending.RemoveAt(0, Count, EAllowShrinking::No);
}

bool FRTSOrderInbox::Query(FRTSStartWire Wire, const double Now, FRTSStartWire& Reply)
{
	const uint16 Retry = M_Quota.Charge(Now, Wire.Data.Num(), true);
	const uint32 Id = Wire.Number();
	if (not Wire.Complete() || not Id || (Id > M_Received && Id != M_Current.Id))
	{
		return Malformed();
	}
	if (Retry || Id > M_Processed)
	{
		return true;
	}
	const auto* const Cached = M_Cache.Find(Id);
	Reply.Put(M_Processed);
	if (Cached)
	{
		Cached->Receipt.Write(Reply);
		return true;
	}
	FRTSOrderReceipt Expired;
	Expired.Id = Id;
	Expired.Reason = ERTSOrderReason::Expired;
	Expired.Write(Reply);
	return true;
}
