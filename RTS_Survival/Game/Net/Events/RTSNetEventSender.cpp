// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetEventSender.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTSNetFeedback.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Net/Smoke/PlayCheck/RTSTextPlayCheck.h"
#endif

bool FRTSNetEventSender::Add(FRTSNetEvent Event)
{
	const auto Priority = Event.Priority();
	const bool bAssured = Priority == ERTSNetPriority::Assured;
	if (bM_Reset || Priority == ERTSNetPriority::State || not FRTSNetEventWire::Valid(Event))
	{
		return false;
	}
	if (bAssured && M_Assured >= MaxWaiting)
	{
		bM_Reset = true;
		return false;
	}
	if (not bAssured && M_Pending.Num() - M_Assured >= MaxWaiting)
	{
		return false;
	}
	M_NextCheckInMs = 0;
	FPending& Pending = M_Pending.AddDefaulted_GetRef();
	if (bAssured)
	{
		++M_Assured;
		bM_DrainingDeaths = bM_DrainingDeaths && Event.Type == ERTSNetEventType::Death;
		Pending.Serial = M_NextSerial++;
		Event.Sequence = uint16(Pending.Serial);
	}
	Pending.Event = Event;
	Pending.Lifetime = Event.LifetimeMs();
	Pending.Priority = Priority;
	IncludeIfDue(Pending, M_Pending.Num() - 1);
	FRTSNetSmokeFight::Event(Event, 0);
	return true;
}

void FRTSNetEventSender::BeginFrame(const FRTSNetEventFrame& Frame)
{
	const bool bSamePolicy = M_Frame.ResendMs == Frame.ResendMs && M_Frame.Copies == Frame.Copies;
	M_Frame = Frame;
	M_Frame.Copies = FMath::Clamp(Frame.Copies, 1, 3);
	M_Staged.Reset();
	if (bSamePolicy && Frame.StampMs - M_LastCheckMs < M_NextCheckInMs)
	{
		return;
	}
	M_LastCheckMs = Frame.StampMs;
	M_NextCheckInMs = MAX_uint32;
	M_Assured = 0;
	M_FirstSerial = M_NextSerial;
	for (auto& Ready : M_Ready)
	{
		Ready = FReady();
	}
	int32 Retained = 0;
	M_Pending.RemoveAll([this, &Retained](const FPending& Pending)
	{
		const FRTSNetEvent& Event = Pending.Event;
		if (Pending.bAcked && (Pending.Priority != ERTSNetPriority::Assured || Pending.Sends >= M_Frame.Copies))
		{
			return true;
		}
		const uint32 Lifetime = Pending.Lifetime;
		if (Lifetime && M_Frame.StampMs - Event.StampMs > Lifetime)
		{
			if (Event.Type == ERTSNetEventType::Break && not Pending.bAcked)
			{
				ExpiredFacets.Add(Event);
			}
			++Stats.Expired;
			return true;
		}
		if (Pending.Priority == ERTSNetPriority::Assured && M_Assured++ == 0)
		{
			M_FirstSerial = Pending.Serial;
		}
		ScheduleCheck(Pending);
		IncludeIfDue(Pending, Retained++);
		return false;
	});
}

void FRTSNetEventSender::ScheduleCheck(const FPending& Pending)
{
	if (not M_NextCheckInMs)
	{
		return;
	}
	const uint32 SinceSend = M_Frame.StampMs - Pending.LastStamp;
	if (Pending.Sends < M_Frame.Copies || SinceSend >= M_Frame.ResendMs)
	{
		M_NextCheckInMs = 0;
		return;
	}
	M_NextCheckInMs = FMath::Min(M_NextCheckInMs, M_Frame.ResendMs - SinceSend);
	if (Pending.Lifetime)
	{
		const uint32 Age = M_Frame.StampMs - Pending.Event.StampMs;
		M_NextCheckInMs = FMath::Min(M_NextCheckInMs, Pending.Lifetime - Age + 1u);
	}
}

void FRTSNetEventSender::IncludeIfDue(const FPending& Pending, const int32 Index)
{
	if (not Due(Pending))
	{
		return;
	}
	auto& Ready = M_Ready[uint8(Pending.Priority)];
	if (Ready.Count++ == 0)
	{
		Ready.First = Index;
	}
}

bool FRTSNetEventSender::Due(const FPending& Pending) const
{
	// An unacked hole must never age out of the client's sequence window.
	if (Pending.Priority == ERTSNetPriority::Assured && Pending.Serial - M_FirstSerial >= Window)
	{
		return false;
	}
	if (Pending.Sends == 0)
	{
		return true;
	}
	return Pending.Priority == ERTSNetPriority::Assured && Pending.LastFrame != M_Frame.Frame
		&& (Pending.Sends < M_Frame.Copies
			|| (not Pending.bAcked && M_Frame.StampMs - Pending.LastStamp >= M_Frame.ResendMs));
}

// A death anywhere in the roster advances the generation. Send queued soldier cues under
// their original batch generation so an unrelated casualty cannot erase a burst or retarget it.
uint8 FRTSNetEventSender::BatchGeneration(const ERTSNetPriority Priority) const
{
	if (Priority == ERTSNetPriority::Burst || Priority == ERTSNetPriority::Cosmetic)
	{
		for (int32 Index = M_Ready[uint8(Priority)].First; Index < M_Pending.Num(); ++Index)
		{
			const auto& Pending = M_Pending[Index];
			if (Pending.Event.Address.Kind == ERTSNetAddressKind::Soldier
				&& Pending.Priority == Priority && Due(Pending))
			{
				return Pending.Event.Generation;
			}
		}
	}
	return M_Frame.Generation;
}

bool FRTSNetEventSender::Stage(const ERTSNetPriority Priority, FRTSNetMoveBatchWriter& Writer)
{
	M_Staged.Reset();
	if (not HasDue(Priority))
	{
		return false;
	}
	const uint8 Generation = BatchGeneration(Priority);
	uint8 Bytes[FRTSNetEventWire::MaxEntryBytes];
	for (int32 Index = M_Ready[uint8(Priority)].First; Index < M_Pending.Num(); ++Index)
	{
		FPending& Pending = M_Pending[Index];
		if (Pending.Priority != Priority || not Due(Pending)
			|| (Pending.Priority != ERTSNetPriority::Assured && Pending.Event.Address.Kind == ERTSNetAddressKind::Soldier
				&& Pending.Event.Generation != Generation))
		{
			continue;
		}
		const bool bCheckAgain = Pending.Event.Type == ERTSNetEventType::BehaviourFeedback
			|| (Pending.Event.Type == ERTSNetEventType::SoftCue && Pending.Event.FeedbackSubject.IsValid());
		if (bCheckAgain
			&& not FRTSNetFeedback::Allowed(Pending.Event.FeedbackSubject.Get()))
		{
			Pending.bAcked = true;
			++Pending.Sends;
			--M_Ready[uint8(Priority)].Count;
			continue;
		}
		const int32 Size = FRTSNetEventWire::WriteValidated(Pending.Event, M_Frame.StampMs, Bytes);
		if (not Writer.TryAppendEntry(Bytes, Size))
		{
			break;
		}
		M_Staged.Add(FStaged{Index, Size});
		if (Pending.Priority == ERTSNetPriority::Assured && M_Staged.Num() == MaxSequences)
		{
			break;
		}
	}
	return not M_Staged.IsEmpty();
}

void FRTSNetEventSender::Commit(const uint16 BatchNumber)
{
	FBatch& Batch = M_Ring[BatchNumber % FRTSNetSentBatchRing::Capacity];
	Batch.Number = BatchNumber;
	Batch.Count = 0;
	for (const FStaged& Staged : M_Staged)
	{
		FPending& Pending = M_Pending[Staged.Index];
		auto& Ready = M_Ready[uint8(Pending.Priority)];
		--Ready.Count;
		if (Staged.Index == Ready.First)
		{
			++Ready.First;
		}
		Pending.LastStamp = M_Frame.StampMs;
		Pending.LastFrame = M_Frame.Frame;
		Stats.Bytes[uint8(Pending.Event.Type)] += Staged.Bytes;
		Stats.Resends += Pending.Sends >= M_Frame.Copies ? 1 : 0;
		Stats.Entries[uint8(Pending.Event.Type)] += Pending.Sends == 0 ? 1 : 0;
		++Pending.Sends;
#if RTS_WITH_MAP_TESTS
		if (Pending.Event.Type == ERTSNetEventType::BehaviourFeedback)
		{
			URTSTextPlayCheck::Sent(Pending.Event);
		}
#endif
		if (Pending.Priority == ERTSNetPriority::Assured)
		{
			Batch.Serials[Batch.Count++] = Pending.Serial;
			continue;
		}
		Pending.bAcked = true;
	}
	M_Staged.Reset();
}

void FRTSNetEventSender::ReleaseBatchSlot(const uint16 Number)
{
	M_Ring[Number % FRTSNetSentBatchRing::Capacity].Count = 0;
}

void FRTSNetEventSender::Ack(const FBatch& Batch)
{
	if (Batch.Count == 0)
	{
		return;
	}
	int32 Index = 0;
	for (FPending& Pending : M_Pending)
	{
		if (Pending.Priority != ERTSNetPriority::Assured)
		{
			continue;
		}
		while (Index < Batch.Count && int32(Pending.Serial - Batch.Serials[Index]) > 0)
		{
			++Index;
		}
		if (Index == Batch.Count)
		{
			break;
		}
		if (not Pending.bAcked && Pending.Serial == Batch.Serials[Index])
		{
			M_NextCheckInMs = 0;
			Pending.bAcked = true;
			if (Pending.Event.Type == ERTSNetEventType::Break || Pending.Event.Type == ERTSNetEventType::Death)
			{
				DeliveredFacets.Add(Pending.Event);
			}
		}
	}
}

void FRTSNetEventSender::NoteBatchesAcked(const FRTSNetAckedBatches& Acked)
{
	for (int32 Index = 0; Index < FMath::Min(Acked.Num, Acked.MaxBatches); ++Index)
	{
		const uint16 Number = Acked.BatchNumbers[Index];
		FBatch& Batch = M_Ring[Number % FRTSNetSentBatchRing::Capacity];
		if (Batch.Number == Number)
		{
			Ack(Batch);
			Batch.Count = 0;
		}
	}
}

bool FRTSNetEventSender::NeedsReset() const
{
	return bM_Reset;
}

int32 FRTSNetEventSender::Waiting() const
{
	return M_Assured;
}

void FRTSNetEventSender::Reset(const bool bKeepDeaths)
{
	M_NextCheckInMs = 0;
	M_Pending.RemoveAll([bKeepDeaths](const FPending& Pending)
	{
		return not bKeepDeaths || Pending.bAcked || Pending.Event.Type != ERTSNetEventType::Death;
	});
	// Retain the original serial so an ACK lost before reset cannot duplicate a played death.
	M_Staged.Reset();
	for (auto& Ready : M_Ready)
	{
		Ready = FReady();
	}
	M_Assured = M_Pending.Num();
	bM_DrainingDeaths = bKeepDeaths;
	M_FirstSerial = M_Assured ? M_Pending[0].Serial : M_NextSerial;
	bM_Reset = false;
	++Stats.Resets;
	for (FBatch& Batch : M_Ring)
	{
		Batch.Count = 0;
	}
}
